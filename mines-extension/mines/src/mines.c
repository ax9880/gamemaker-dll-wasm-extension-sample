/*
 * mines.c: Minesweeper clone with sophisticated grid generation.
 *
 * To include new grids:
 *
 *  - Add a line last in the GRIDLIST macro (if not last, then old
 *    game parameters and saved games will stop working).
 *
 *  - If the grid type has non-trivial grid description strings, then
 *    make a decision about how to generate one and add that to the
 *    switch statement in new_game_desc. Also update the switch
 *    statement in validate_desc, so it knows to expect a grid_desc.
 *
 *  - Check the MAX_EDGES and MAX_NEIGHBOURS defines and update if needed.
 *
 *  - If cursor should be supported, add a section in the
 *    update_neighbours function.
 *
 *  - If the topology is non-trivial, e.g., cyclic, add a section in
 *    update_neighbours and update the IS_CYCLIC define.
 *
 *  - The define GRID_DIAGNOSTICS might be helpful for the last three
 *    points.
 *
 *  - Find valid size parameters and add an entry in validate_params.
 *
 *  - Play it from the customs menu and experiment with parameters.
 *    When a good parameter set is found, consider it for inclusion in
 *    the menus.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include <tgmath.h>

#ifdef TIME_MINELAYOUT
#include "time.h"
#endif

#include "puzzles.h"
#include "grid.h"

#include "mines.h"

#define PREFERRED_TILE_SIZE 20

#define MAX_NEIGHBOURS 16

#define IS_CYCLIC(type) (type == MINES_GRID_SQUARE_CYCLIC ||    \
                         type == MINES_GRID_HONEYCOMB_CYCLIC || \
                         type == MINES_GRID_TRIANGULAR_CYCLIC)

#define GRIDLIST(A)                 \
    A("Squares", SQUARE, SQUARE, 1) \
    /* end of list */

#define GRID_NAME(title, gtype, mtype, scale) title,
#define GRID_CONFIG(title, gtype, mtype, scale) ":" title
#define GRID_MINESTYPE(title, gtype, mtype, scale) MINES_GRID_##mtype,
#define GRID_GRIDTYPE(title, gtype, mtype, scale) GRID_##gtype,
#define GRID_SCALE(title, gtype, mtype, scale) scale,

enum game_type
{
    GRIDLIST(GRID_MINESTYPE)
};

#define GRID_CONFIGS GRIDLIST(GRID_CONFIG)

static grid_type grid_types[] = {GRIDLIST(GRID_GRIDTYPE)};
#define NUM_GRID_TYPES (sizeof(grid_types) / sizeof(grid_types[0]))

static float grid_scale[] = {GRIDLIST(GRID_SCALE)};

#define MINES_PROPORTION_DENOM 10000
#define MINES_PROPORTION_PERCENT (MINES_PROPORTION_DENOM / 100)

struct tile_info
{
    /* bounding box in screen coordinates plus one pixel */
    int bb_xmin, bb_ymin, bb_xmax, bb_ymax;
    int order;
    int *coords;
};

struct rim_info
{
    int bb_xmin, bb_ymin, bb_xmax, bb_ymax;
    int coords[2 * 4]; /* This is double storage: half of the
                        * coordinates are also in the next neighbour.
                        * However, trying to put everything into one
                        * array to avoid this double storage
                        * complicates the code significantly.
                        */
};

struct game_params
{
    int w, h;

    /* The number of mines can be specified either absolutely, or as a
     * proportion of eligible cells after the first click. If it's a
     * proportion, it's stored (internally) as the numerator of a
     * fraction which has denominator MINES_PROPORTION_DENOM. */
    bool nmines_is_proportion;
    int nmines;

    enum game_type type;
    bool unique;

    /* For non-interactive generation, you can set this to override
     * the randomised first-click location. */
    int first_click_tile;
};

struct mine_layout
{
    /*
     * This structure is shared between all the game_states for a
     * given instance of the puzzle, so we reference-count it.
     */
    int refcount;
    bool *mines;
    /*
     * If we haven't yet actually generated the mine layout, here's
     * all the data we will need to do so.
     */
    bool nmines_is_proportion;
    int nmines;
    bool unique;
    random_state *rs;
    midend *me; /* to give back the new game desc */
    /*
     * After we generate a layout on the first click, we want to
     * remember what the location of that click was, so that we can
     * mark the square if the user undoes the click, so they know
     * which is the safe starting square.
     */
    int start_tile;
};

struct game_state
{
    int w, h;
    bool dead, won, used_solve;
    struct mine_layout *layout; /* real mine positions */
    struct grid_info *grid;
    signed char *board; /* player knowledge */
    /*
     * Each item in the `board' array is one of the following values:
     *
     * 	- 0 to MAX_NEIGHBOURS mean the square is open and has a
     * 	  surrounding mine count.
     *
     *  - -1 means the square is marked as a mine.
     *
     *  - -2 means the square is unknown.
     *
     * 	- -3 means the square is marked with a question mark.
     *
     * 	- 64 means the square has had a mine revealed when the game
     * 	  was lost.
     *
     * 	- 65 means the square had a mine revealed and this was the
     * 	  one the player hits.
     *
     * 	- 66 means the square has a crossed-out mine because the
     * 	  player had incorrectly marked it.
     */
};

struct grid_info
{
    /*
     * This structure is shared between all the game_states for a
     * given instance of the puzzle, so we reference-count it.
     */
    int refcount;
    enum game_type type;
    grid *game_grid;
    struct tile_info *tiles;
    struct rim_info *rims;
    grid_dot **rim_dots;
    char *desc;
    int tilesize; /* tile size from generated grid, scaled for Mines */
    int ntiles;   /* Number of tiles/faces in grid */
    int nrims;    /* Number of rim edges */
    int nsize;    /* size of neighbours array per tile */
    int *neighbours;
    /*
     * neighbours is a 2D-array flattened, thus indexed by i*nsize + j
     * where i is the index of the tile we want the neighbours of and
     * j is 0 ... nsize-1.  The value is the index of the tile.  The
     * array is filled with -1.
     */

    bool has_cursor; /* true if the cursor movements arrays are defined. */
    int *cursor_right, *cursor_left, *cursor_up, *cursor_down;
};

/* ----------------------------------------------------------------------
 * Grid generation and handling routines.
 */

/*
 * Insert a neighbour in the neighbours array but check first that it
 * is not there already.  Assumes that nind is already filled with -1.
 */
static void insert_neighbour(int *nind, int neighbour)
{
    int i = 0;
    while (nind[i] >= 0)
    {
        if (nind[i] == neighbour)
            return;
        i++;
    }
    nind[i] = neighbour;
}

static void update_neighbours(const game_params *params, struct grid_info *gi)
{
    int x, y, dx, dy;
    int i, j, k, ni, base;
    int w = params->w;
    int h = params->h;
    grid_face *new_face;
    int max_neighbours = 0;
    int num_neighbours;
    int *nind;

    switch (params->type)
    {
    default:

        /* Phase 1: Calculate maximum number of neighbours. */
        for (i = 0; i < gi->ntiles; i++)
        {
            num_neighbours = 0;
            for (j = 0; j < gi->game_grid->faces[i]->order; j++)
            {
                for (k = 0; k < gi->game_grid->faces[i]->dots[j]->order; k++)
                {
                    if (gi->game_grid->faces[i]->dots[j]->faces[k] != NULL)
                        num_neighbours += 1;
                }
                /* One of those faces we counted was the face we counting
                 * neighbours of.
                 */
                num_neighbours -= 1;
                if (gi->game_grid->faces[i]->edges[j]->face1 != NULL &&
                    gi->game_grid->faces[i]->edges[j]->face2 != NULL)
                    /* An "edge neighbour" have been counted twice since
                     * it belongs to both the edges end dots.
                     */
                    num_neighbours -= 1;
            }
            max_neighbours = max(max_neighbours, num_neighbours);
        }
#ifdef GRID_DIAGNOSTICS
        printf("Max number of neighbours: %d\n", max_neighbours);
#endif
        assert(max_neighbours <= MAX_NEIGHBOURS);
        gi->nsize = max_neighbours;

        /* Phase 2: Find the neighbours and fill in the neighbours array. */
        nind = snewn(gi->ntiles * max_neighbours, int);
        for (i = 0; i < gi->ntiles * max_neighbours; i++)
            nind[i] = -1;

        for (i = 0; i < gi->ntiles; i++)
        {
            base = i * max_neighbours;
            for (j = 0; j < gi->game_grid->faces[i]->order; j++)
            {
                for (k = 0; k < gi->game_grid->faces[i]->dots[j]->order; k++)
                {
                    new_face = gi->game_grid->faces[i]->dots[j]->faces[k];
                    if (new_face == NULL || new_face->index == i)
                        continue;
                    insert_neighbour(&nind[base], new_face->index);
                }
            }
        }
    }

    gi->neighbours = nind;

#ifdef GRID_DIAGNOSTICS
    {
        /* Do not halt on error here.  It is rather helpful to be able
         * to play around with the cursor in the grid and learn about
         * index numbers of tiles.
         */

        bool found;
        for (i = 0; i < gi->ntiles; i++)
            for (j = 0; j < gi->nsize; j++)
                if (nind[i * gi->nsize + j] < -2 ||
                    nind[i * gi->nsize + j] >= gi->ntiles)
                {
                    printf("Neighbour array error nind[%d*nsize+%d] = %d\n",
                           i, j, nind[i * gi->nsize + j]);
                }

        for (i = 0; i < gi->ntiles; i++)
        {
            for (j = 0; j < gi->nsize; j++)
            {
                int tile = nind[i * gi->nsize + j];
                if (tile >= 0)
                {
                    found = false;
                    for (k = 0; k < gi->nsize; k++)
                    {
                        if (nind[tile * gi->nsize + k] == i)
                        {
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                    {
                        printf("Neighbour array error: tile %d is "
                               "neighbour to %d but not the reverse\n",
                               i, tile);
                    }
                }
            }
        }
    }
#endif
}

static void update_cursor(const game_params *params, struct grid_info *gi)
{
    int i, j;
    int w = params->w;
    int h = params->h;
    int *cur_right, *cur_left, *cur_up, *cur_down;

    /* Update cursor movement arrays */
    cur_right = snewn(gi->ntiles, int);
    cur_left = snewn(gi->ntiles, int);
    cur_up = snewn(gi->ntiles, int);
    cur_down = snewn(gi->ntiles, int);

    gi->has_cursor = true;
    switch (params->type)
    {
    default:
        gi->has_cursor = false;
        for (i = 0; i < gi->ntiles; i++)
        {
            cur_right[i] = -1;
            cur_left[i] = -1;
            cur_up[i] = -1;
            cur_down[i] = -1;
        }
    }

#ifdef GRID_DIAGNOSTICS
    {
        for (i = 0; i < gi->ntiles; i++)
        {
            if (cur_right[i] < -1 || cur_right[i] >= gi->ntiles)
                printf("Cursor array error cur_right[%d] = %d\n", i, cur_right[i]);
            if (cur_left[i] < -1 || cur_left[i] >= gi->ntiles)
                printf("Cursor array error cur_left[%d] = %d\n", i, cur_left[i]);
            if (cur_up[i] < -1 || cur_up[i] >= gi->ntiles)
                printf("Cursor array error cur_up[%d] = %d\n", i, cur_up[i]);
            if (cur_down[i] < -1 || cur_down[i] >= gi->ntiles)
                printf("Cursor array error cur_down[%d] = %d\n", i, cur_down[i]);
        }
    }
#endif

    gi->cursor_right = cur_right;
    gi->cursor_left = cur_left;
    gi->cursor_up = cur_up;
    gi->cursor_down = cur_down;
}

static struct grid_info *new_grid(const game_params *params, char *desc)
{
    int i, j, nrims;
    struct grid_info *ret = snew(struct grid_info);

    ret->refcount = 1;
    ret->game_grid = grid_new(grid_types[params->type],
                              params->w, params->h, desc);
    ret->type = params->type;
    ret->ntiles = ret->game_grid->num_faces;
    ret->tilesize = round(ret->game_grid->tilesize * grid_scale[params->type]);
    if (desc)
        ret->desc = dupstr(desc);
    else
        ret->desc = NULL;

#ifdef GRID_DIAGNOSTICS
    printf("Number of tiles: %d, w=%d, h=%d\n",
           ret->ntiles, params->w, params->h);
#endif

    /* Calculate all incentre */
    for (i = 0; i < ret->ntiles; i++)
        grid_find_incentre(ret->game_grid->faces[i]);

    update_neighbours(params, ret);
    update_cursor(params, ret);

    /*
     * We just allocate the tile_info array here.  It is filled in by
     * the drawing routines.
     */
    ret->tiles = snewn(ret->ntiles, struct tile_info);
    for (i = 0; i < ret->ntiles; i++)
    {
        ret->tiles[i].order = ret->game_grid->faces[i]->order;
        ret->tiles[i].coords = snewn(2 * ret->game_grid->faces[i]->order, int);
    }

    /* Count outside edges */
    nrims = 0;
    for (i = 0; i < ret->game_grid->num_edges; i++)
        if (ret->game_grid->edges[i]->face1 == NULL ||
            ret->game_grid->edges[i]->face2 == NULL)
            nrims++;
    ret->nrims = nrims;

    ret->rims = snewn(nrims, struct rim_info);

    grid_edge *e = NULL;
    ret->rim_dots = snewn(nrims, grid_dot *);
    /* find an outer edge */
    for (i = 0; i < ret->game_grid->num_edges; i++)
    {
        if (ret->game_grid->edges[i]->face1 == NULL ||
            ret->game_grid->edges[i]->face2 == NULL)
        {
            e = ret->game_grid->edges[i];
            break;
        }
    }
    assert(e != NULL);

    grid_face *f = NULL;
    grid_dot *d = NULL;
    /* find out which side is outwards (needed for ligh or dark higlightning) */
    f = (e->face1 != NULL) ? e->face1 : e->face2;
    for (i = 0; i < f->order; i++)
    {
        if (f->dots[i] == e->dot1)
        {
            if (f->dots[(i + 1) % f->order] == e->dot2)
            {
                d = e->dot2;
            }
            else
            {
                d = e->dot1;
            }
            break;
        }
    }
    for (i = 0; i < nrims; i++)
    {
        ret->rim_dots[i] = d;
        for (j = 0; j < d->order; j++)
        {
            if (d->edges[j] == e)
                continue;
            if (d->edges[j]->face1 == NULL || d->edges[j]->face2 == NULL)
            {
                e = d->edges[j];
                break;
            }
        }
        d = (d == e->dot1) ? e->dot2 : e->dot1;
    }
    assert(d == ret->rim_dots[0]); /* This could happen if the grid has a
                                    * hole, i.e., the rim is not just
                                    * one loop.
                                    */
    return ret;
}

static void free_grid_info(struct grid_info *gi)
{
    int i;

    sfree(gi->neighbours);
    sfree(gi->cursor_right);
    sfree(gi->cursor_left);
    sfree(gi->cursor_up);
    sfree(gi->cursor_down);
    for (i = 0; i < gi->ntiles; i++)
        sfree(gi->tiles[i].coords);
    sfree(gi->tiles);
    sfree(gi->rims);
    sfree(gi->rim_dots);
    sfree(gi->desc);
    grid_free(gi->game_grid);
    sfree(gi);
}

/* ----------------------------------------------------------------------
 * Helper functions for parsing percentages in game_params strings
 */

typedef struct
{
    char buf[32];
} mines_prop_buf;

/* ----------------------------------------------------------------------
 * params handling routines and menues
 */

static const char *validate_params(const game_params *params, bool full)
{
    int whmin = min(params->w, params->h);
    int whmax = max(params->w, params->h);
    const char *err;

    /* General constraints for all grids. */

    if (params->type < 0 || params->type >= NUM_GRID_TYPES)
        return "Illegal grid type";

    if (params->w < 0 || params->h < 0)
        return "Width and height may not be negative";
    if (params->w == 0 || params->h == 0)
        return "Width and height may not be zero";
    if (whmin < 0)
        return "Width and height must not be negative";
    if (whmin < 1)
        return "Width and height must not be zero";
    if (params->nmines_is_proportion)
    {
        if (params->nmines < 0)
            return "Mine proportion may not be negative";
        if (params->nmines == 0)
            return "Mine proportion may not be zero";
        if (params->nmines > MINES_PROPORTION_DENOM)
            return "Mine proportion may not exceed 100%";
    }
    else
    {
        if (params->nmines < 0)
            return "Mine count may not be negative";
        if (params->nmines < 1)
            return "Number of mines must be greater than zero";
    }

    err = grid_validate_params(grid_types[params->type], params->w, params->h);
    if (err != NULL)
        return err;

    /* Grid specific constraints */
    switch (params->type)
    {
    case (MINES_GRID_SQUARE):
        /*
         * Lower limit on grid size: each dimension must be at least 3.
         * 1 is theoretically workable if rather boring, but 2 is a
         * real problem: there is often _no_ way to generate a uniquely
         * solvable 2xn Mines grid. You either run into two mines
         * blocking the way and no idea what's behind them, or one mine
         * and no way to know which of the two rows it's in. If the
         * mine count is even you can create a soluble grid by packing
         * all the mines at one end (so that when you hit a two-mine
         * wall there are only as many covered squares left as there
         * are mines); but if it's odd, you are doomed, because you
         * _have_ to have a gap somewhere which you can't determine the
         * position of.
         */
        if (full && params->unique && whmin <= 2)
            return "Width and height must both be greater than two for this grid.";
        if (whmax < 4)
            return "At least one of width and height must be larger than three";
        break;
    }

    /*
     * FIXME: Need more constraints here. Not sure what the
     * sensible limits for Minesweeper actually are. The limits
     * probably ought to change, however, depending on uniqueness.
     */

    return NULL;
}

/* ----------------------------------------------------------------------
 * Minesweeper solver, used to ensure the generated grids are
 * solvable without having to take risks.
 */

static bool is_neighbour_of(struct grid_info *gi, int tile1, int tile2)
{
    int i;

    if (tile1 < 0 || tile2 < 0)
        return false;

    for (i = tile1 * gi->nsize; i < (tile1 + 1) * gi->nsize; i++)
        if (tile2 == gi->neighbours[i])
            return true;
    return false;
}

/* ----------------------------------------------------------------------
 * Sets and todo list
 */

/*
 * We store a number of small localised sets in a double linked list,
 * each with a mine count. We also keep some of those sets linked
 * together into a to-do list.
 */

struct set
{
    int tile[MAX_NEIGHBOURS];
    int n; /* Number of items in this set. */
    short mines;
    bool todo;
    struct set *todo_prev, *todo_next; /* todo list */
    struct set *all_prev, *all_next;   /* All sets in store */
};

struct setstore
{
    int n; /* Number of sets in all-store */
    struct set *all_head, *all_tail;
    struct set *todo_head, *todo_tail;
};

#ifdef SOLVER_DIAGNOSTICS
static void setprint(struct set *s)
{
    int i;
    for (i = 0; i < s->n; i++)
        printf("%d ", s->tile[i]);
    printf("mines: %d\n", s->mines);
}
#endif

static struct setstore *ss_new(void)
{
    struct setstore *ss = snew(struct setstore);
    ss->todo_head = ss->todo_tail = NULL;
    ss->all_head = ss->all_tail = NULL;
    ss->n = 0;
    return ss;
}

static struct set *set_new(void)
{
    struct set *s = snew(struct set);
    s->n = 0;
    s->todo_next = s->todo_prev = NULL;
    s->all_next = s->all_prev = NULL;
    s->mines = 0;
    s->todo = false;
    return s;
}

static struct set *set_dup(struct set *s)
{
    int i;
    struct set *ret = snew(struct set);
    ret->n = s->n;
    ret->todo_next = ret->todo_prev = NULL;
    ret->all_next = ret->all_prev = NULL;
    ret->mines = s->mines;
    ret->todo = false;
    for (i = 0; i < s->n; i++)
        ret->tile[i] = s->tile[i];
    return ret;
}

/*
 * Remove tile from set.
 * Does not update the mine count.
 */
static void set_remove_tile(struct set *s, int tile)
{
    int i, j;
    for (i = 0; i < s->n; i++)
    {
        if (s->tile[i] == tile)
        {
            for (j = i; j < s->n - 1; j++)
                s->tile[j] = s->tile[j + 1];
            s->n--;
            return;
        }
    }
    /* We should never come here! */
    assert(!"Tried to remove non-present tile from set");
}

/*
 * Take two input sets, a and b, and calculate its wings, i.e. a-b and b-a.
 * The output wings are assumed to be empty at start of the function.
 */
static void setwings(struct set *a, struct set *b,
                     struct set *wing1, struct set *wing2)
{
    int i = 0, j = 0;

    wing1->n = 0;
    wing2->n = 0;
    while (i < a->n && j < b->n)
    {
        if (a->tile[i] < b->tile[j])
            wing1->tile[wing1->n++] = a->tile[i++];
        else if (a->tile[i] > b->tile[j])
            wing2->tile[wing2->n++] = b->tile[j++];
        else
            i++, j++;
    }

    while (i < a->n)
        wing1->tile[wing1->n++] = a->tile[i++];

    while (j < b->n)
        wing2->tile[wing2->n++] = b->tile[j++];
}

/*
 * Take two input sets, and return true if they overlap.
 */
static bool setoverlap(struct set *a, struct set *b)
{
    int i = 0, j = 0;
    while (i < a->n && j < b->n)
    {
        if (a->tile[i] == b->tile[j])
            return true;
        if (a->tile[i] < b->tile[j])
            i++;
        else
            j++;
    }
    return false;
}

/*
 * Check if a set contains a given tile.
 */
static bool setcontains(struct set *s, int tile)
{
    int i;
    for (i = 0; i < s->n; i++)
        if (s->tile[i] == tile)
            return true;

    return false;
}

static void ss_add_todo(struct setstore *ss, struct set *s)
{
    if (s->todo)
        return; /* already on it */

#ifdef SOLVER_DIAGNOSTICS
    printf("adding set on todo list: ");
    setprint(s);
#endif

    s->todo_prev = ss->todo_tail;
    if (s->todo_prev)
        s->todo_prev->todo_next = s;
    else
        ss->todo_head = s;
    ss->todo_tail = s;
    s->todo_next = NULL;
    s->todo = true;
}

static int intcmp(const void *a, const void *b)
{
    int ia = *((int *)a);
    int ib = *((int *)b);
    return (ia < ib) ? -1 : +1; /* Equal should not happen */
}

static void ss_add(struct setstore *ss, struct set *s)
{
    struct set *find;

    /*
     * Add a set to the store.
     */

    /* First sort it */
    qsort(s->tile, s->n, sizeof(int), intcmp);

    /* Check if it exist already */
    for (find = ss->all_head; find; find = find->all_next)
    {
        if (find->n != s->n)
            continue;
        int i;
        bool differ = false;
        for (i = 0; i < s->n; i++)
        {
            if (find->tile[i] != s->tile[i])
            {
                differ = true;
                break;
            }
        }
        if (!differ)
        {
            /*
             * This set already existed! Free it and return.
             */
            sfree(s);
            return;
        }
    }

    s->all_next = NULL;
    s->all_prev = ss->all_tail;
    if (s->all_prev)
        s->all_prev->all_next = s;
    ss->all_tail = s;
    if (!ss->all_head)
        ss->all_head = s;
    ss->n++;

    /*
     * We've added a new set to the all-list, so put it on the todo
     * list.
     */
    ss_add_todo(ss, s);
}

static void ss_remove(struct setstore *ss, struct set *s)
{
    struct set *next = s->todo_next, *prev = s->todo_prev;

#ifdef SOLVER_DIAGNOSTICS
    printf("removing set ");
    setprint(s);
#endif
    /*
     * Remove s from the todo list.
     */
    if (prev)
        prev->todo_next = next;
    else if (s == ss->todo_head)
        ss->todo_head = next;

    if (next)
        next->todo_prev = prev;
    else if (s == ss->todo_tail)
        ss->todo_tail = prev;

    s->todo = false;

    /*
     * Remove s from the all list.
     */
    next = s->all_next;
    prev = s->all_prev;
    if (prev)
        prev->all_next = next;
    else if (s == ss->all_head)
        ss->all_head = next;

    if (next)
        next->all_prev = prev;
    else if (s == ss->all_tail)
        ss->all_tail = prev;

    ss->n--;

    /*
     * Destroy the actual set structure.
     */
    sfree(s);
}

/*
 * Check if a set already in the store is a copy of another set.  If
 * so, remove it, otherwise add it to the todo-list if it is not
 * already added.
 */
static void ss_check_uniq(struct setstore *ss, struct set *s)
{
    int i;
    struct set *find;

    for (find = ss->all_head; find; find = find->all_next)
    {
        if (find == s || find->n != s->n)
            continue;
        bool equal = true;
        for (i = 0; i < s->n; i++)
            if (find->tile[i] != s->tile[i])
            {
                equal = false;
                break;
            }
        if (equal)
        {
            /* They are equal */
            ss_remove(ss, s);
            return;
        }
    }
    /* If we gets here, it means the set is uniq.  Add it to the todo-list. */
    if (!s->todo)
        ss_add_todo(ss, s);
}

/*
 * Return a dynamically allocated list of all the sets which
 * contains a provided tile.
 */
static struct set **ss_contains(struct setstore *ss, int tile)
{
    struct set **ret = NULL;
    int nret = 0, retsize = 0;
    struct set *find;

    for (find = ss->all_head; find; find = find->all_next)
    {
        int i;
        for (i = 0; i < find->n; i++)
        {
            if (find->tile[i] == tile)
            {
                /*
                 * Found the tile.
                 */
                if (nret >= retsize)
                {
                    retsize = nret + 32;
                    ret = sresize(ret, retsize, struct set *);
                }
                ret[nret++] = find;

                break;
            }
        }
    }
    ret = sresize(ret, nret + 1, struct set *);
    ret[nret] = NULL;

    return ret;
}

/*
 * Return a dynamically allocated list of all the sets which
 * overlap a provided input set.
 */
static struct set **ss_overlap(struct setstore *ss, struct set *s)
{
    struct set **ret = NULL;
    int nret = 0, retsize = 0;

    struct set *find;

    for (find = ss->all_head; find; find = find->all_next)
    {
        int i = 0, j = 0;
        while (i < s->n && j < find->n)
        {
            if (s->tile[i] == find->tile[j])
            {
                /*
                 * There's an overlap.
                 */
                if (nret >= retsize)
                {
                    retsize = nret + 32;
                    ret = sresize(ret, retsize, struct set *);
                }
                ret[nret++] = find;

                break;
            }
            if (s->tile[i] < find->tile[j])
                i++;
            else
                j++;
        }
    }

    ret = sresize(ret, nret + 1, struct set *);
    ret[nret] = NULL;

    return ret;
}

/*
 * Get an element from the head of the set todo list.
 */
static struct set *ss_todo(struct setstore *ss)
{
    if (ss->todo_head)
    {
        struct set *ret = ss->todo_head;
        ss->todo_head = ret->todo_next;
        if (ss->todo_head)
            ss->todo_head->todo_prev = NULL;
        else
            ss->todo_tail = NULL;
        ret->todo_next = ret->todo_prev = NULL;
        ret->todo = false;
        return ret;
    }
    else
    {
        return NULL;
    }
}

struct squaretodo
{
    int *next;
    int head, tail;
};

static void std_add(struct squaretodo *std, int i)
{
    if (std->tail >= 0)
        std->next[std->tail] = i;
    else
        std->head = i;
    std->tail = i;
    std->next[i] = -1;
}

typedef int (*open_cb)(void *, int);

static void known_squares(struct squaretodo *std,
                          signed char *board,
                          open_cb open, void *openctx,
                          struct set *s, bool mine)
{
    int i, tile;

    for (i = 0; i < s->n; i++)
    {
        /*
         * It's possible that this square is _already_
         * known, in which case we don't try to add it to
         * the list twice.
         */
        tile = s->tile[i];
        if (board[tile] == -2)
        {
            if (mine)
            {
                board[tile] = -1; /* and don't open it! */
            }
            else
            {
                board[tile] = open(openctx, tile);
                assert(board[tile] != -1); /* *bang* */
            }
            std_add(std, tile);
        }
    }
}

/* ----------------------------------------------------------------------
 * Solver
 */

/*
 * This is data returned from the `perturb' function. It details
 * which squares have become mines and which have become clear. The
 * solver is (of course) expected to honourably not use that
 * knowledge directly, but to efficently adjust its internal data
 * structures and proceed based on only the information it
 * legitimately has.
 */
struct perturbation
{
    int tile;
    int delta; /* +1 == become a mine; -1 == cleared */
};
struct perturbations
{
    int n;
    struct perturbation *changes;
};

/* Used for backwards compatibility with old Square mines */
struct setsort
{
    struct set *this;
    int tile; /* Virtual upper left tile */
    short mask;
};

/* Used for backwards compatibility with old Square mines */
static int setsort_cmp(const void *arg_a, const void *arg_b)
{
    struct setsort *a = (struct setsort *)arg_a;
    struct setsort *b = (struct setsort *)arg_b;

    if (a->tile < b->tile)
        return -1;
    if (a->tile > b->tile)
        return +1;
    if (a->mask < b->mask)
        return -1;
    if (a->mask > b->mask)
        return +1;
    return 0;
}

/*
 * Main solver entry point. You give it a board of existing
 * knowledge (-1 for a square known to be a mine, 0-MAX_NEIGHBOURS for empty
 * squares with a given number of neighbours, -2 for completely
 * unknown), plus a function which you can call to open new squares
 * once you're confident of them. It fills in as much more of the
 * board as it can.
 *
 * Return value is:
 *
 *  - -1 means deduction stalled and nothing could be done
 *  - 0 means deduction succeeded fully
 *  - >0 means deduction succeeded but some number of perturbation
 *    steps were required; the exact return value is the number of
 *    perturb calls.
 */

typedef struct perturbations *(*perturb_cb)(void *, signed char *, struct set *);

static int minesolve(struct grid_info *gi, int w, int h, int n, signed char *board,
                     open_cb open,
                     perturb_cb perturb,
                     void *ctx, random_state *rs)
{
    struct setstore *ss = ss_new();
    struct set **list;
    struct squaretodo astd, *std = &astd;
    int i, j;
    int tile;
    int nperturbs = 0;

    /*
     * Set up a linked list of squares with known contents, so that
     * we can process them one by one.
     */
    std->next = snewn(gi->ntiles, int);
    std->head = std->tail = -1;

    /*
     * Initialise that list with all known squares in the input
     * board.
     */
    for (i = 0; i < gi->ntiles; i++)
        if (board[i] != -2)
            std_add(std, i);

    /*
     * Main deductive loop.
     */
    while (1)
    {
        bool done_something = false;
        struct set *s;

        /*
         * If there are any known squares on the todo list, process
         * them and construct a set for each.
         */
        while (std->head != -1)
        {
            tile = std->head;
#ifdef SOLVER_DIAGNOSTICS
            printf("known square at %d [%d]\n", tile, board[tile]);
#endif
            std->head = std->next[tile];
            if (std->head == -1)
                std->tail = -1;

            if (board[tile] >= 0)
            {
                int mines, ni;
#ifdef SOLVER_DIAGNOSTICS
                printf("creating set around this square\n");
#endif
                /*
                 * Empty square. Construct the set of non-known squares
                 * around this one, and determine its mine count.
                 */
                mines = board[tile];
                s = set_new();
                for (j = 0; j < gi->nsize; j++)
                {
                    ni = gi->neighbours[tile * gi->nsize + j];
                    if (ni >= 0)
                    {
#ifdef SOLVER_DIAGNOSTICS
                        printf("board %d = %d\n", ni, board[ni]);
#endif
                        if (board[ni] == -1)
                            mines--;
                        else if (board[ni] == -2)
                            s->tile[s->n++] = ni;
                    }
                }
                if (s->n > 0)
                {
                    s->mines = mines;
                    ss_add(ss, s);
                }
                else
                {
                    sfree(s);
                }
            }

            /*
             * Now, whether the square is empty or full, we must
             * find any set which contains it and replace it with
             * one which does not.
             */
            {
#ifdef SOLVER_DIAGNOSTICS
                printf("finding sets containing known square %d\n", tile);
#endif
                list = ss_contains(ss, tile);

                for (j = 0; list[j]; j++)
                {
                    s = list[j];

                    /*
                     * Remove the newly known square.
                     */
                    set_remove_tile(s, tile);

                    /*
                     * Compute the new mine count.
                     */
                    if (board[tile] == -1)
                        s->mines--;

                    /*
                     * Check if the modified set is already on the
                     * store or is empty.  Remove it if it is.
                     */

                    if (s->n == 0)
                        ss_remove(ss, s);
                    else
                        ss_check_uniq(ss, s);
                }

                sfree(list);
            }

            /*
             * Marking a fresh square as known certainly counts as
             * doing something.
             */
            done_something = true;
        }

        /*
         * Now pick a set off the to-do list and attempt deductions
         * based on it.
         */
        if ((s = ss_todo(ss)) != NULL)
        {

#ifdef SOLVER_DIAGNOSTICS
            printf("set to do: ");
            setprint(s);
#endif
            /*
             * Firstly, see if this set has a mine count of zero or
             * of its own cardinality.
             */
            if (s->mines == 0 || s->mines == s->n)
            {
                /*
                 * If so, we can immediately mark all the squares
                 * in the set as known.
                 */
#ifdef SOLVER_DIAGNOSTICS
                printf("easy\n");
#endif
                known_squares(std, board, open, ctx, s, (s->mines != 0));

                /*
                 * Having done that, we need do nothing further
                 * with this set; marking all the squares in it as
                 * known will eventually eliminate it, and will
                 * also permit further deductions about anything
                 * that overlaps it.
                 */
                continue;
            }

            /*
             * Failing that, we now search through all the sets
             * which overlap this one.
             */
            list = ss_overlap(ss, s);

            for (j = 0; list[j]; j++)
            {
                struct set *s2 = list[j];
                struct set wing1, wing2;

                if (s == s2)
                    continue;

                /*
                 * Find the non-overlapping parts s2-s and s-s2,
                 * and their cardinalities.
                 *
                 * I'm going to refer to these parts as `wings'
                 * surrounding the central part common to both
                 * sets. The `s1 wing' is s-s2; the `s2 wing' is
                 * s2-s.
                 */
                setwings(s, s2, &wing1, &wing2);

                /*
                 * If one set has more mines than the other, and
                 * the number of extra mines is equal to the
                 * cardinality of that set's wing, then we can mark
                 * every square in the wing as a known mine, and
                 * every square in the other wing as known clear.
                 */
                if (wing1.n == s->mines - s2->mines ||
                    wing2.n == s2->mines - s->mines)
                {
                    known_squares(std, board, open, ctx,
                                  &wing1, (wing1.n == s->mines - s2->mines));
                    known_squares(std, board, open, ctx,
                                  &wing2, (wing2.n == s2->mines - s->mines));
                    continue;
                }

                /*
                 * Failing that, see if one set is a subset of the
                 * other. If so, we can divide up the mine count of
                 * the larger set between the smaller set and its
                 * complement, even if neither smaller set ends up
                 * being immediately clearable.
                 */
                if (wing1.n == 0 && wing2.n != 0)
                {
                    /* s is a subset of s2. */
                    assert(s2->mines > s->mines);
                    wing2.mines = s2->mines - s->mines;
                    ss_add(ss, set_dup(&wing2));
                }
                else if (wing2.n == 0 && wing1.n != 0)
                {
                    /* s2 is a subset of s. */
                    assert(s->mines > s2->mines);
                    wing1.mines = s->mines - s2->mines;
                    ss_add(ss, set_dup(&wing1));
                }
            }

            sfree(list);

            /*
             * In this situation we have definitely done
             * _something_, even if it's only reducing the size of
             * our to-do list.
             */
            done_something = true;
        }
        else if (n >= 0)
        {
            /*
             * We have nothing left on our todo list, which means
             * all localised deductions have failed. Our next step
             * is to resort to global deduction based on the total
             * mine count. This is computationally expensive
             * compared to any of the above deductions, which is
             * why we only ever do it when all else fails, so that
             * hopefully it won't have to happen too often.
             *
             * If you pass n<0 into this solver, that informs it
             * that you do not know the total mine count, so it
             * won't even attempt these deductions.
             */

            int minesleft, squaresleft;
            int nsets, cursor;
            bool setused[10];

            /*
             * Start by scanning the current board state to work out
             * how many unknown squares we still have, and how many
             * mines are to be placed in them.
             */
            squaresleft = 0;
            minesleft = n;
            for (i = 0; i < gi->ntiles; i++)
            {
                if (board[i] == -1)
                    minesleft--;
                else if (board[i] == -2)
                    squaresleft++;
            }

#ifdef SOLVER_DIAGNOSTICS
            printf("global deduction time: squaresleft=%d minesleft=%d\n",
                   squaresleft, minesleft);
            if (gi->type == MINES_GRID_SQUARE)
            {
                int x, y;
                for (y = 0; y < h; y++)
                {
                    for (x = 0; x < w; x++)
                    {
                        int v = board[y * w + x];
                        if (v == -1)
                            putchar('*');
                        else if (v == -2)
                            putchar('?');
                        else if (v == 0)
                            putchar('-');
                        else
                            putchar('0' + v);
                    }
                    putchar('\n');
                }
            }
#endif

            /*
             * If there _are_ no unknown squares, we have actually
             * finished.
             */
            if (squaresleft == 0)
            {
                assert(minesleft == 0);
                break;
            }

            /*
             * First really simple case: if there are no more mines
             * left, or if there are exactly as many mines left as
             * squares to play them in, then it's all easy.
             */
            if (minesleft == 0 || minesleft == squaresleft)
            {
                for (i = 0; i < gi->ntiles; i++)
                    if (board[i] == -2)
                    {
                        struct set s;
                        s.n = 1;
                        s.tile[0] = i;
                        known_squares(std, board, open, ctx,
                                      &s, minesleft != 0);
                    }
                continue; /* now go back to main deductive loop */
            }

            /*
             * Failing that, we have to do some _real_ work.
             * Ideally what we do here is to try every single
             * combination of the currently available sets, in an
             * attempt to find a disjoint union (i.e. a set of
             * squares with a known mine count between them) such
             * that the remaining unknown squares _not_ contained
             * in that union either contain no mines or are all
             * mines.
             *
             * Actually enumerating all 2^n possibilities will get
             * a bit slow for large n, so I artificially cap this
             * recursion at n=10 to avoid too much pain.
             */
            nsets = ss->n;
            if (nsets <= lenof(setused))
            {
                /*
                 * Doing this with actual recursive function calls
                 * would get fiddly because a load of local
                 * variables from this function would have to be
                 * passed down through the recursion. So instead
                 * I'm going to use a virtual recursion within this
                 * function. The way this works is:
                 *
                 *  - we have an array `setused', such that setused[n]
                 *    is true if set n is currently in the union we
                 *    are considering.
                 *
                 *  - we have a value `cursor' which indicates how
                 *    much of `setused' we have so far filled in.
                 *    It's conceptually the recursion depth.
                 *
                 * We begin by setting `cursor' to zero. Then:
                 *
                 *  - if cursor can advance, we advance it by one. We
                 *    set the value in `setused' that it went past to
                 *    true if that set is disjoint from anything else
                 *    currently in `setused', or to false otherwise.
                 *
                 *  - If cursor cannot advance because it has
                 *    reached the end of the setused list, then we
                 *    have a maximal disjoint union. Check to see
                 *    whether its mine count has any useful
                 *    properties. If so, mark all the squares not
                 *    in the union as known and terminate.
                 *
                 *  - If cursor has reached the end of setused and the
                 *    algorithm _hasn't_ terminated, back cursor up to
                 *    the nearest true entry, reset it to false, and
                 *    advance cursor just past it.
                 *
                 *  - If we attempt to back up to the nearest 1 and
                 *    there isn't one at all, then we have gone
                 *    through all disjoint unions of sets in the
                 *    list and none of them has been helpful, so we
                 *    give up.
                 */
                struct set *sets[lenof(setused)];
                struct set *s = ss->all_head;
                for (i = 0; i < nsets; i++)
                {
                    sets[i] = s;
                    s = s->all_next;
                }

                cursor = 0;
                while (1)
                {

                    if (cursor < nsets)
                    {
                        bool ok = true;

                        /* See if any existing set overlaps this one. */
                        for (i = 0; i < cursor; i++)
                            if (setused[i] &&
                                setoverlap(sets[cursor], sets[i]))
                            {
                                ok = false;
                                break;
                            }

                        if (ok)
                        {
                            /*
                             * We're adding this set to our union,
                             * so adjust minesleft and squaresleft
                             * appropriately.
                             */
                            minesleft -= sets[cursor]->mines;
                            squaresleft -= sets[cursor]->n;
                        }

                        setused[cursor++] = ok;
                    }
                    else
                    {
#ifdef SOLVER_DIAGNOSTICS
                        printf("trying a set combination with %d %d\n",
                               squaresleft, minesleft);
#endif /* SOLVER_DIAGNOSTICS */

                        /*
                         * We've reached the end. See if we've got
                         * anything interesting.
                         */
                        if (squaresleft > 0 &&
                            (minesleft == 0 || minesleft == squaresleft))
                        {
                            /*
                             * We have! There is at least one
                             * square not contained within the set
                             * union we've just found, and we can
                             * deduce that either all such squares
                             * are mines or all are not (depending
                             * on whether minesleft==0). So now all
                             * we have to do is actually go through
                             * the board, find those squares, and
                             * mark them.
                             */
                            for (i = 0; i < gi->ntiles; i++)
                                if (board[i] == -2)
                                {
                                    bool outside = true;
                                    for (j = 0; j < nsets; j++)
                                        if (setused[j] &&
                                            setcontains(sets[j], i))
                                        {
                                            outside = false;
                                            break;
                                        }
                                    if (outside)
                                    {
                                        struct set s;
                                        s.tile[0] = i;
                                        s.n = 1;
                                        known_squares(std, board,
                                                      open, ctx,
                                                      &s, minesleft != 0);
                                    }
                                }

                            done_something = true;
                            break; /* return to main deductive loop */
                        }

                        /*
                         * If we reach here, then this union hasn't
                         * done us any good, so move on to the
                         * next. Backtrack cursor to the nearest 1,
                         * change it to a 0 and continue.
                         */
                        while (--cursor >= 0 && !setused[cursor])
                            ;
                        if (cursor >= 0)
                        {
                            assert(setused[cursor]);

                            /*
                             * We're removing this set from our
                             * union, so re-increment minesleft and
                             * squaresleft.
                             */
                            minesleft += sets[cursor]->mines;
                            squaresleft += sets[cursor]->n;

                            setused[cursor++] = false;
                        }
                        else
                        {
                            /*
                             * We've backtracked all the way to the
                             * start without finding a single 1,
                             * which means that our virtual
                             * recursion is complete and nothing
                             * helped.
                             */
                            break;
                        }
                    }
                }
            }
        }

        if (done_something)
            continue;

#ifdef SOLVER_DIAGNOSTICS
        /*
         * Dump the current known state of the board.
         */
        printf("solver ran out of steam, ret=%d, board:\n", nperturbs);
        if (gi->type == MINES_GRID_SQUARE)
        {
            int x, y;
            for (y = 0; y < h; y++)
            {
                for (x = 0; x < w; x++)
                {
                    int v = board[y * w + x];
                    if (v == -1)
                        putchar('*');
                    else if (v == -2)
                        putchar('?');
                    else if (v == 0)
                        putchar('-');
                    else
                        putchar('0' + v);
                }
                putchar('\n');
            }
        }
        {
            struct set *s;

            for (s = ss->all_head; s; s = s->all_next)
            {
                int i;
                printf("remaining set:");
                for (i = 0; i < s->n; i++)
                    printf(" %d", s->tile[i]);
                printf(" %d\n", s->mines);
            }
        }
#endif
        if (gi->type == MINES_GRID_SQUARE && ss->n >= 2)
        {
            /*
             * To be compatible with older versions of Mines we need
             * to make sure the present code generates the same game.
             * Therefore, sort the remaining sets in the same order as
             * they would have had in the old code.
             */
#ifdef SOLVER_DIAGNOSTICS
            printf("Sorting the remaining sets for backwards compatibility.\n");
#endif
            struct setsort *sa = snewn(ss->n, struct setsort);
            int i = 0;
            struct set *iter;
            for (iter = ss->all_head; iter; iter = iter->all_next)
            {
                int j;
                int x, y;
                int xmin = iter->tile[0] % w;
                int ymin = iter->tile[0] / w;
                short mask = 0;
                mask = 1;
                for (j = 0; j < iter->n; j++)
                {
                    x = iter->tile[j] % w;
                    y = iter->tile[j] / w;
                    if (x < xmin)
                    {
                        mask <<= x - xmin;
                        xmin = x;
                    }
                    mask += 1 << ((y - ymin) * 3 + (x - xmin));
                }
                sa[i].this = iter;
                sa[i].tile = ymin * w + xmin;
                sa[i].mask = mask;
                i++;
            }
            qsort(sa, ss->n, sizeof(struct setsort), setsort_cmp);

            /* Now implement the new order */
            for (j = 0; j < ss->n - 1; j++)
                sa[j].this->all_next = sa[j + 1].this;
            for (j = 1; j < ss->n; j++)
                sa[j].this->all_prev = sa[j - 1].this;
            sa[0].this->all_prev = NULL;
            sa[ss->n - 1].this->all_next = NULL;
            ss->all_head = sa[0].this;
            ss->all_tail = sa[ss->n - 1].this;

            sfree(sa);
        }

        /*
         * Now we really are at our wits' end as far as solving
         * this board goes. Our only remaining option is to call
         * a perturb function and ask it to modify the board to
         * make it easier.
         */
        if (perturb)
        {
            struct perturbations *ret;
            struct set *s;

            nperturbs++;

            /*
             * Choose a set at random from the current selection,
             * and ask the perturb function to either fill or empty
             * it.
             *
             * If we have no sets at all, we must give up.
             */
            if (ss->all_head == NULL)
            {
#ifdef SOLVER_DIAGNOSTICS
                printf("perturbing on entire unknown set\n");
#endif
                ret = perturb(ctx, board, NULL);
            }
            else
            {
                i = random_upto(rs, ss->n);
                for (s = ss->all_head; i > 0; i--, s = s->all_next)
                    ;
#ifdef SOLVER_DIAGNOSTICS
                printf("perturbing on set ");
                setprint(s);
#endif
                ret = perturb(ctx, board, s);
            }

            if (ret)
            {
                assert(ret->n > 0); /* otherwise should have been NULL */

                /*
                 * A number of squares have been fiddled with, and
                 * the returned structure tells us which. Adjust
                 * the mine count in any set which overlaps one of
                 * those squares, and put them back on the to-do
                 * list. Also, if the square itself is marked as a
                 * known non-mine, put it back on the squares-to-do
                 * list.
                 */
                for (i = 0; i < ret->n; i++)
                {
#ifdef SOLVER_DIAGNOSTICS
                    printf("perturbation %s mine at %d\n",
                           ret->changes[i].delta > 0 ? "added" : "removed",
                           ret->changes[i].tile);
#endif
                    if (ret->changes[i].delta < 0 &&
                        board[ret->changes[i].tile] != -2)
                    {
                        std_add(std, ret->changes[i].tile);
                    }

                    list = ss_contains(ss, ret->changes[i].tile);

                    for (j = 0; list[j]; j++)
                    {
                        list[j]->mines += ret->changes[i].delta;
                        ss_add_todo(ss, list[j]);
                    }

                    sfree(list);
                }

                /*
                 * Now free the returned data.
                 */
                sfree(ret->changes);
                sfree(ret);

#ifdef SOLVER_DIAGNOSTICS
                /*
                 * Dump the current known state of the board.
                 */
                if (gi->type == MINES_GRID_SQUARE)
                {
                    int x, y;
                    printf("state after perturbation:\n");
                    for (y = 0; y < h; y++)
                    {
                        for (x = 0; x < w; x++)
                        {
                            int v = board[y * w + x];
                            if (v == -1)
                                putchar('*');
                            else if (v == -2)
                                putchar('?');
                            else if (v == 0)
                                putchar('-');
                            else
                                putchar('0' + v);
                        }
                        putchar('\n');
                    }

                    {
                        struct set *s;
                        for (s = ss->all_head; s; s = s->all_next)
                        {
                            printf("remaining set: ");
                            setprint(s);
                        }
                    }
                }
#endif

                /*
                 * And now we can go back round the deductive loop.
                 */
                continue;
            }
        }

        /*
         * If we get here, even that didn't work (either we didn't
         * have a perturb function or it returned failure), so we
         * give up entirely.
         */
        break;
    }

    /*
     * See if we've got any unknown squares left.
     */
    for (i = 0; i < gi->ntiles; i++)
        if (board[i] == -2)
        {
            nperturbs = -1; /* failed to complete */
            break;
        }

    /*
     * Free the set list and square-todo list.
     */
    {
        struct set *s;
        if (ss->all_head)
        {
            for (s = ss->all_head->all_next; s; s = s->all_next)
                sfree(s->all_prev);
            sfree(ss->all_tail);
        }
        sfree(ss);
        sfree(std->next);
    }

    return nperturbs;
}

/* ----------------------------------------------------------------------
 * Grid generator which uses the above solver.
 */

struct minectx
{
    bool *mines, *opened;
    int w, h;
    struct grid_info *grid;
    int start_tile;
    bool allow_big_perturbs;
    int nperturbs_since_last_new_open;
    random_state *rs;
};

static int mineopen(void *vctx, int tile)
{
    struct minectx *ctx = (struct minectx *)vctx;
    int i, n;

    assert(0 <= tile && tile < ctx->grid->ntiles);
    if (ctx->mines[tile])
        return -1; /* *bang* */

    if (!ctx->opened[tile])
    {
        ctx->opened[tile] = true;
        ctx->nperturbs_since_last_new_open = 0;
    }

    n = 0;
    for (i = tile * ctx->grid->nsize; i < (tile + 1) * ctx->grid->nsize; i++)
        if (ctx->grid->neighbours[i] >= 0 &&
            ctx->mines[ctx->grid->neighbours[i]])
            n++;

    return n;
}

/* Structure used internally to mineperturb(). */
struct square
{
    int tile, type, random;
};

static int squarecmp(const void *av, const void *bv)
{
    const struct square *a = (const struct square *)av;
    const struct square *b = (const struct square *)bv;
    if (a->type < b->type)
        return -1;
    else if (a->type > b->type)
        return +1;
    else if (a->random < b->random)
        return -1;
    else if (a->random > b->random)
        return +1;
    else if (a->tile < b->tile)
        return -1;
    else if (a->tile > b->tile)
        return +1;
    return 0;
}

/*
 * Normally this function is passed a set description.
 * On occasions, though, there is no _localised_ set being used,
 * and the set being perturbed is supposed to be the entirety of
 * the unreachable area. This is signified by the special case
 * s == NULL: in this case, anything labelled -2 in the board is part
 * of the set.
 *
 * Allowing perturbation in this special case appears to make it
 * guaranteeably possible to generate a workable board for any mine
 * density, but they tend to be a bit boring, with mines packed
 * densely into far corners of the board and the remainder being
 * less dense than one might like. Therefore, to improve overall
 * board quality I disable this feature for the first few attempts,
 * and fall back to it after no useful board has been generated.
 */
static struct perturbations *mineperturb(void *vctx, signed char *board,
                                         struct set *s)
{
    struct minectx *ctx = (struct minectx *)vctx;
    struct square *sqlist;
    int i, tile, n, nfull, nempty;
    struct square **tofill, **toempty, **todo;
    int ntofill, ntoempty, ntodo, dtodo, dset;
    struct perturbations *ret;
    int *setlist;

    if (s == NULL && !ctx->allow_big_perturbs)
    {
#ifdef GENERATION_DIAGNOSTICS
        printf("big perturbs forbidden on this run\n");
#endif
        return NULL;
    }

    ctx->nperturbs_since_last_new_open++;
    if (ctx->nperturbs_since_last_new_open >= ctx->w ||
        ctx->nperturbs_since_last_new_open >= ctx->h)
    {
#ifdef GENERATION_DIAGNOSTICS
        printf("too many perturb attempts without opening a new square\n");
#endif
        return NULL;
    }

#ifdef GENERATION_DIAGNOSTICS
    if (ctx->grid->type == MINES_GRID_SQUARE ||
        ctx->grid->type == MINES_GRID_SQUARE_CYCLIC)
    {
        int yy, xx;
        printf("board before perturbing:\n");
        for (yy = 0; yy < ctx->h; yy++)
        {
            for (xx = 0; xx < ctx->w; xx++)
            {
                int tile = yy * ctx->w + xx;
                int v = ctx->mines[tile];
                if (tile == ctx->start_tile)
                {
                    assert(!v);
                    putchar('S');
                }
                else if (v)
                {
                    putchar('*');
                }
                else
                {
                    putchar('-');
                }
            }
            putchar('\n');
        }
        printf("\n");
    }
#endif

    /*
     * Make a list of all the squares in the board which we can
     * possibly use. This list should be in preference order, which
     * means
     *
     *  - first, unknown squares on the boundary of known space
     *  - next, unknown squares beyond that boundary
     * 	- as a very last resort, known squares, but not within one
     * 	  square of the starting position.
     *
     * Each of these sections needs to be shuffled independently.
     * We do this by preparing list of all squares and then sorting
     * it with a random secondary key.
     */
    sqlist = snewn(ctx->grid->ntiles, struct square);
    n = 0;
    for (tile = 0; tile < ctx->grid->ntiles; tile++)
    {
        /*
         * If this square is too near the starting position,
         * don't put it on the list at all.
         */
        if (tile == ctx->start_tile ||
            is_neighbour_of(ctx->grid, tile, ctx->start_tile))
            continue;

        /*
         * If this square is in the input set, also don't put
         * it on the list!
         */
        if ((s == NULL && board[tile] == -2) ||
            (s != NULL && setcontains(s, tile)))
            continue;

        sqlist[n].tile = tile;

        if (board[tile] != -2)
        {
            sqlist[n].type = 3; /* known square */
        }
        else
        {
            /*
             * Unknown square. Examine everything around it and
             * see if it borders on any known squares. If it
             * does, it's class 1, otherwise it's 2.
             */
            int j, ni;
            sqlist[n].type = 2;

            for (j = 0; j < ctx->grid->nsize; j++)
            {
                ni = ctx->grid->neighbours[tile * ctx->grid->nsize + j];
                if (ni >= 0 && board[ni] != -2)
                {
                    sqlist[n].type = 1;
                    break;
                }
            }
        }

        /*
         * Finally, a random number to cause qsort to
         * shuffle within each group.
         */
        sqlist[n].random = random_bits(ctx->rs, 31);

        n++;
    }

    qsort(sqlist, n, sizeof(struct square), squarecmp);

    /*
     * Now count up the number of full and empty squares in the set
     * we've been provided.
     */
#ifdef GENERATION_DIAGNOSTICS
    printf("perturb wants to fill or empty these squares:");
#endif
    nfull = nempty = 0;
    if (s)
    {
        for (i = 0; i < s->n; i++)
        {
            tile = s->tile[i];
#ifdef GENERATION_DIAGNOSTICS
            printf(" (%d)", tile);
#endif
            if (ctx->mines[tile])
                nfull++;
            else
                nempty++;
        }
    }
    else
    {
        for (i = 0; i < ctx->grid->ntiles; i++)
        {
            if (board[i] == -2)
            {
#ifdef GENERATION_DIAGNOSTICS
                printf(" (%d)", i);
#endif
                if (ctx->mines[i])
                    nfull++;
                else
                    nempty++;
            }
        }
    }

#ifdef GENERATION_DIAGNOSTICS
    {
        int i;
        printf("\nperturb set includes %d full, %d empty\n", nfull, nempty);
        printf("source squares in preference order:");
        for (i = 0; i < n; i++)
            printf(" %d", sqlist[i].tile);
        printf("\n");
    }
#endif

    /*
     * Now go through our sorted list until we find either `nfull'
     * empty squares, or `nempty' full squares; these will be
     * swapped with the appropriate squares in the set to either
     * fill or empty the set while keeping the same number of mines
     * overall.
     */
    ntofill = ntoempty = 0;
    if (s)
    {
        tofill = snewn(n, struct square *);
        toempty = snewn(n, struct square *);
    }
    else
    {
        tofill = snewn(ctx->grid->ntiles, struct square *);
        toempty = snewn(ctx->grid->ntiles, struct square *);
    }
    for (i = 0; i < n; i++)
    {
        struct square *sq = &sqlist[i];
        if (ctx->mines[sq->tile])
            toempty[ntoempty++] = sq;
        else
            tofill[ntofill++] = sq;
        if (ntofill == nfull || ntoempty == nempty)
            break;
    }

#ifdef GENERATION_DIAGNOSTICS
    printf("can fill %d (of %d) or empty %d (of %d)\n",
           ntofill, nfull, ntoempty, nempty);
#endif

    /*
     * If we haven't found enough empty squares outside the set to
     * empty it into _or_ enough full squares outside it to fill it
     * up with, we'll have to settle for doing only a partial job.
     * In this case we choose to always _fill_ the set (because
     * this case will tend to crop up when we're working with very
     * high mine densities and the only way to get a solvable board
     * is going to be to pack most of the mines solidly around the
     * edges). So now our job is to make a list of the empty
     * squares in the set, and shuffle that list so that we fill a
     * random selection of them.
     */
    if (ntofill != nfull && ntoempty != nempty)
    {
        int k;

        assert(ntoempty != 0);

        setlist = snewn(ctx->grid->ntiles, int);
        i = 0;
        if (s)
        {
            for (i = 0; i < s->n; i++)
            {
                tile = s->tile[i];
                if (!ctx->mines[tile])
                    setlist[i++] = tile;
            }
        }
        else
        {
            int tile;
            for (tile = 0; tile < ctx->grid->ntiles; tile++)
                if (board[tile] == -2)
                {
                    if (!ctx->mines[tile])
                        setlist[i++] = tile;
                }
        }
        assert(i > ntoempty);
        /*
         * Now pick `ntoempty' items at random from the list.
         */
#ifdef GENERATION_DIAGNOSTICS
        printf("doing a partial fill:");
#endif

        for (k = 0; k < ntoempty; k++)
        {
            int index = k + random_upto(ctx->rs, i - k);
            int tmp;

            tmp = setlist[k];
            setlist[k] = setlist[index];
            setlist[index] = tmp;

#ifdef GENERATION_DIAGNOSTICS
            printf(" (%d)", setlist[index]);
#endif
        }
#ifdef GENERATION_DIAGNOSTICS
        printf("\n");
#endif
    }
    else
        setlist = NULL;

    /*
     * Now we're pretty much there. We need to either
     * 	(a) put a mine in each of the empty squares in the set, and
     * 	    take one out of each square in `toempty'
     * 	(b) take a mine out of each of the full squares in the set,
     * 	    and put one in each square in `tofill'
     * depending on which one we've found enough squares to do.
     *
     * So we start by constructing our list of changes to return to
     * the solver, so that it can update its data structures
     * efficiently rather than having to rescan the whole board.
     */
    ret = snew(struct perturbations);
    if (ntofill == nfull)
    {
        todo = tofill;
        ntodo = ntofill;
        dtodo = +1;
        dset = -1;
        sfree(toempty);
    }
    else
    {
        /*
         * (We also fall into this case if we've constructed a
         * setlist.)
         */
        todo = toempty;
        ntodo = ntoempty;
        dtodo = -1;
        dset = +1;
        sfree(tofill);
    }
    ret->n = 2 * ntodo;
    ret->changes = snewn(ret->n, struct perturbation);
    for (i = 0; i < ntodo; i++)
    {
        ret->changes[i].tile = todo[i]->tile;
        ret->changes[i].delta = dtodo;
    }
    /* now i == ntodo */
    if (setlist)
    {
        int j;
        assert(todo == toempty);
        for (j = 0; j < ntoempty; j++)
        {
            ret->changes[i].tile = setlist[j];
            ret->changes[i].delta = dset;
            i++;
        }
        sfree(setlist);
    }
    else if (s)
    {
        int j;
        for (j = 0; j < s->n; j++)
        {
            tile = s->tile[j];
            int currval = (ctx->mines[tile] ? +1 : -1);
            if (dset == -currval)
            {
                ret->changes[i].tile = tile;
                ret->changes[i].delta = dset;
                i++;
            }
        }
    }
    else
    {
        int tile;
        for (tile = 0; tile < ctx->grid->ntiles; tile++)
        {
            if (board[tile] == -2)
            {
                int currval = (ctx->mines[tile] ? +1 : -1);
                if (dset == -currval)
                {
                    ret->changes[i].tile = tile;
                    ret->changes[i].delta = dset;
                    i++;
                }
            }
        }
    }
    assert(i == ret->n);

    sfree(sqlist);
    sfree(todo);

    /*
     * Having set up the precise list of changes we're going to
     * make, we now simply make them and return.
     */
    for (i = 0; i < ret->n; i++)
    {
        int delta, tile;

        tile = ret->changes[i].tile;
        delta = ret->changes[i].delta;

        /*
         * Check we're not trying to add an existing mine or remove
         * an absent one.
         */
        assert((delta < 0) ^ (ctx->mines[tile] == 0));

        /*
         * Actually make the change.
         */
        ctx->mines[tile] = (delta > 0);

        /*
         * Update any numbers already present in the board.
         */
        int j;
        for (j = 0; j < ctx->grid->nsize; j++)
        {
            int ni = ctx->grid->neighbours[tile * ctx->grid->nsize + j];
            if (ni >= 0 && board[ni] != -2)
            {
                if (board[ni] >= 0)
                    board[ni] += delta;
            }
        }
        if (board[tile] != -2)
        {
            /*
             * The square itself is marked as known in
             * the board. Mark it as a mine if it's a
             * mine, or else work out its number.
             */
            if (delta > 0)
            {
                board[tile] = -1;
            }
            else
            {
                int j2, ni2, minecount = 0;
                for (j2 = 0; j2 < ctx->grid->nsize; j2++)
                {
                    ni2 = ctx->grid->neighbours[tile * ctx->grid->nsize + j2];
                    if (ni2 >= 0 && ctx->mines[ni2])
                        minecount++;
                }
                board[tile] = minecount;
            }
        }
    }

#ifdef GENERATION_DIAGNOSTICS
    if (ctx->grid->type == MINES_GRID_SQUARE ||
        ctx->grid->type == MINES_GRID_SQUARE_CYCLIC)
    {
        int yy, xx;
        printf("board after perturbing:\n");
        for (yy = 0; yy < ctx->h; yy++)
        {
            for (xx = 0; xx < ctx->w; xx++)
            {
                int tile = yy * ctx->w + xx;
                int v = ctx->mines[tile];
                if (tile == ctx->start_tile)
                {
                    assert(!v);
                    putchar('S');
                }
                else if (v)
                {
                    putchar('*');
                }
                else
                {
                    putchar('-');
                }
            }
            putchar('\n');
        }
        printf("\n");
    }
#endif

    return ret;
}

static bool *minegen(struct grid_info *gi, int w, int h,
                     bool nmines_is_proportion, int nmines,
                     int tile, bool unique, random_state *rs,
                     int *nominal_mines_out)
{
    bool *ret = snewn(gi->ntiles, bool);
    bool success;
    int ntries = 0;

    do
    {
        int n;

        success = false;
        ntries++;

        memset(ret, 0, gi->ntiles);

        /*
         * Start by placing n mines (or as many as we can), none of
         * which is at x,y or within one square of it.
         */
        {
            int *tmp = snewn(gi->ntiles, int);
            int i, k, nn;

            /*
             * Write down the list of possible mine locations.
             */
            k = 0;
            for (i = 0; i < gi->ntiles; i++)
                if (i != tile && !is_neighbour_of(gi, i, tile))
                    tmp[k++] = i;

            /*
             * Work out how many mines the user has asked for.
             */
            if (nmines_is_proportion)
            {
                /* Take a proportion of the eligible cells */
                n = (long)k * nmines / MINES_PROPORTION_DENOM;
            }
            else
            {
                n = nmines;
            }

            *nominal_mines_out = n;

            /* Reduce that to fit, if there are too many. */
            if (n > k)
                n = k;

            /*
             * Now pick n off the list at random. If we run out of
             * places to put mines, reduce nn to the maximum number we
             * _can_ place.
             */
            nn = n;
            while (nn-- > 0)
            {
                i = random_upto(rs, k);
                ret[tmp[i]] = true;
                tmp[i] = tmp[--k];
            }

            sfree(tmp);
        }

#ifdef GENERATION_DIAGNOSTICS
        if (gi->type == MINES_GRID_SQUARE ||
            gi->type == MINES_GRID_SQUARE_CYCLIC)
        {
            int yy, xx;
            printf("board after initial generation:\n");
            for (yy = 0; yy < h; yy++)
            {
                for (xx = 0; xx < w; xx++)
                {
                    int dind = yy * w + xx;
                    int v = ret[dind];
                    if (dind == tile)
                    {
                        assert(!v);
                        putchar('S');
                    }
                    else if (v)
                    {
                        putchar('*');
                    }
                    else
                    {
                        putchar('-');
                    }
                }
                putchar('\n');
            }
            printf("\n");
        }
#endif

        /*
         * Now set up a results board to run the solver in, and a
         * context for the solver to open squares. Then run the solver
         * repeatedly; if the number of perturb steps ever goes up or
         * it ever returns -1, give up completely.
         *
         * We bypass this bit if we're not after a unique board.
         */
        if (unique)
        {
            signed char *solvegrid = snewn(gi->ntiles, signed char);
            bool *opened = snewn(gi->ntiles, bool);
            struct minectx actx, *ctx = &actx;
            int solveret, prevret = -2;

            memset(opened, 0, gi->ntiles * sizeof(bool));

            ctx->mines = ret;
            ctx->opened = opened;
            ctx->w = w;
            ctx->h = h;
            ctx->grid = gi;
            gi->refcount++;
            ctx->start_tile = tile;
            ctx->rs = rs;
            ctx->allow_big_perturbs = (ntries > 100);
            ctx->nperturbs_since_last_new_open = 0;

            while (1)
            {
                memset(solvegrid, -2, gi->ntiles);
                solvegrid[tile] = mineopen(ctx, tile);
                assert(solvegrid[tile] == 0); /* by deliberate arrangement */

                solveret =
                    minesolve(gi, w, h, n, solvegrid, mineopen, mineperturb, ctx, rs);
                if (solveret < 0 || (prevret >= 0 && solveret >= prevret))
                {
                    success = false;
                    break;
                }
                else if (solveret == 0)
                {
                    success = true;
                    break;
                }
            }

            gi->refcount--;
            assert(gi->refcount > 0);
            sfree(solvegrid);
            sfree(opened);
        }
        else
        {
            success = true;
        }

    } while (!success);

    return ret;
}

static char *describe_layout(enum game_type type, bool *mines, int area,
                             int w, int tile, int n, bool obfuscate,
                             char *desc)
{
    char *ret, *p;
    unsigned char *bmp;
    int i, desclen;

    /*
     * Set up the mine bitmap and obfuscate it.
     */
    bmp = snewn((area + 7) / 8, unsigned char);
    memset(bmp, 0, (area + 7) / 8);
    for (i = 0; i < area; i++)
    {
        if (mines[i])
        {
            bmp[i / 8] |= 0x80 >> (i % 8);
            n--;
        }
    }

    /*
     * Now encode the resulting bitmap in hex. We can work to
     * nibble rather than byte granularity, since the obfuscation
     * function guarantees to return a bit string of the same
     * length as its input.
     */
    if (desc)
        desclen = strlen(desc) + 1;
    else
        desclen = 0;
    ret = snewn((area + 3) / 4 + 100 + desclen, char);
    if (type == MINES_GRID_SQUARE)
    {
        int x = tile % w;
        int y = tile / w;
        p = ret + sprintf(ret, "%d,%d,%s", x, y,
                          obfuscate ? "m" : "u"); /* 'm' == masked */
    }
    else if (desc)
    {
        p = ret + sprintf(ret, "%s_%d,%d,%s", desc, tile, area,
                          obfuscate ? "m" : "u"); /* 'm' == masked */
    }
    else
    {
        p = ret + sprintf(ret, "%d,%d,%s", tile, area,
                          obfuscate ? "m" : "u"); /* 'm' == masked */
    }
    for (i = 0; i < (area + 3) / 4; i++)
    {
        int v = bmp[i / 2];
        if (i % 2 == 0)
            v >>= 4;
        *p++ = "0123456789abcdef"[v & 0xF];
    }
    /* Encode an indication that not all mines were placed */
    if (n > 0)
        sprintf(p, "+%d", n);
    else
        *p = '\0';

    sfree(bmp);

    return ret;
}

static bool *new_mine_layout(struct grid_info *gi, int w, int h,
                             bool nmines_is_proportion, int nmines,
                             int tile, bool unique, random_state *rs,
                             char **game_desc, int *nominal_mines_out)
{
#ifdef TIME_MINELAYOUT
    clock_t before, after;
    before = clock();
#endif
    int nominal_mines;
    bool *mines = minegen(gi, w, h, nmines_is_proportion, nmines,
                          tile, unique, rs, &nominal_mines);
    if (nominal_mines_out)
        *nominal_mines_out = nominal_mines;
#ifdef TIME_MINELAYOUT
    after = clock();
    printf("Mine layout time: %ld ms\n", 1000 * (after - before) / CLOCKS_PER_SEC);
#endif

    if (game_desc)
        *game_desc = describe_layout(gi->type, mines, gi->ntiles, w, tile,
                                     nominal_mines, true, gi->desc);

    return mines;
}

/* ----------------------------------------------------------------------
 * Game routines
 */

static int open_square(game_state *state, int tile)
{
    int w = state->w, h = state->h;

    assert(state->layout->mines == NULL);

    /*
     * We have a preliminary game in which the mine layout
     * hasn't been generated yet. Generate it based on the
     * initial click location.
     */
    int nominal_mines;

    state->layout->mines = new_mine_layout(
        state->grid, w, h,
        state->layout->nmines_is_proportion, state->layout->nmines,
        tile, state->layout->unique, state->layout->rs, NULL /* game description */,
        &nominal_mines);

    /* Rewrite the nominal mine count to be absolute. */
    state->layout->nmines_is_proportion = false;
    state->layout->nmines = nominal_mines;

    /* Record the first-click location, so that if the user
     * undoes this move they can still remember where it was. */
    state->layout->start_tile = tile;

    random_free(state->layout->rs);
    state->layout->rs = NULL;

    return 0;
}

static void free_game(game_state *state)
{
    if (--state->layout->refcount <= 0)
    {
        sfree(state->layout->mines);
        if (state->layout->rs)
            random_free(state->layout->rs);
        sfree(state->layout);
    }
    if (--state->grid->refcount <= 0)
        free_grid_info(state->grid);
    sfree(state->board);
    sfree(state);
}

void fatal(const char *fmt, ...)
{
    // TODO
}

static const char *mines_seed = NULL;
static int mines_seed_size = 0;

static char *mines_output_buffer = NULL;
static int mines_output_buffer_size = 0;

void mines_set_seed(const char *seed, double seed_size)
{
    mines_seed = seed;
    mines_seed_size = (int)seed_size;
}

void mines_set_output_buffer(char *buffer, double buffer_size)
{
    mines_output_buffer = buffer;
    mines_output_buffer_size = (int)buffer_size;
}

double mines_generate_board(const double width, const double height,
                            const double mine_count,
                            const double x_pos, const double y_pos,
                            const double is_no_guess)
{
    if (mines_seed == NULL)
    {
        printf("Seed can't be null, set the seed before calling this function\n");

        return 0;
    }

    game_params params;

    params.w = (int)width;
    params.h = (int)height;
    params.nmines_is_proportion = false;
    params.nmines = (int)mine_count;
    params.type = MINES_GRID_SQUARE;
    params.unique = (bool)is_no_guess;
    params.first_click_tile = -1;

    const char *validation_result = validate_params(&params, true /* full */);

    if (validation_result != NULL)
    {
        printf("Error: %s\n", validation_result);

        return 0;
    }

    // Game state
    game_state *state = snew(game_state);

    state->w = params.w;
    state->h = params.h;
    state->dead = false;
    state->won = false;
    state->used_solve = false;

    // Grid
    state->grid = new_grid(&params, NULL /* grid_desc */);

    // Layout: Real mine positions
    state->layout = snew(struct mine_layout);
    memset(state->layout, 0, sizeof(struct mine_layout));
    state->layout->refcount = 1;
    state->layout->start_tile = -1;
    state->layout->unique = params.unique;

    state->layout->nmines_is_proportion = params.nmines_is_proportion;
    state->layout->nmines = params.nmines;

    // Create random state
    state->layout->rs = random_new(mines_seed, (int)mines_seed_size);

    // wh
    int total_tiles_count = state->grid->ntiles;

    // Board: Player knowledge
    state->board = snewn(total_tiles_count, signed char);
    memset(state->board, -2, total_tiles_count);

    const int x_position = (int)x_pos;
    const int y_position = (int)y_pos;

    if (x_position < 0 || x_position >= params.w)
    {
        printf("X position outside range: %d\n", x_position);

        free_game(state);

        return false;
    }

    if (y_position < 0 || y_position >= params.h)
    {
        printf("Y position outside range: %d\n", y_position);

        free_game(state);

        return false;
    }

    // Convert (x, y) to tile
    int tile = y_position * state->w + x_position;

    open_square(state, tile);

    if (mines_output_buffer_size != state->grid->ntiles)
    {
        printf("Board length mismatch, generated %d tiles but output board is size %d. Set the board before calling this function\n", state->grid->ntiles, mines_output_buffer_size);

        free_game(state);

        return 0;
    }

    assert(mines_output_buffer_size == state->grid->ntiles);

    if (mines_output_buffer == NULL)
    {
        printf("Output buffer can't be null\n");

        free_game(state);

        return 0;
    }

    // Write mine positions in layout
    for (int i = 0; i < mines_output_buffer_size; i++)
    {
        const bool has_mine = (state->layout->mines[i] == true);

        if (has_mine)
        {
            mines_output_buffer[i] = 1;
        }
        else
        {
            mines_output_buffer[i] = 0;
        }
    }

    free_game(state);

    return 1;
}
