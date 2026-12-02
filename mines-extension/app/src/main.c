#include <stdio.h>
#include <string.h>

#include "mines.h"

#define WIDTH 5
#define HEIGHT 5

#define SEED "seed"

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    printf("Hello world\n");

    const char *seed = SEED;
    const double seed_size = sizeof(SEED);

    const double width = WIDTH;
    const double height = HEIGHT;
    const double mine_count = 5*4;

    const double x_pos = 2;
    const double y_pos = 2;

    const bool is_no_guess = true;

    char buffer[WIDTH * HEIGHT];
    double buffer_size = sizeof(buffer);
    memset(buffer, 0, (size_t)buffer_size);

    mines_set_seed(seed, seed_size);
    mines_set_output_buffer(buffer, buffer_size);

    double rc = mines_generate_board(width, height,
                                     mine_count,
                                     x_pos, y_pos,
                                     is_no_guess);

    printf("rc: %f\n", rc);

    int real_mines_count = 0;

    // Print the board
    for (size_t y = 0; y < height; y++)
    {
        for (size_t x = 0; x < width; x++)
        {
            const size_t index = y * height + x;

            if (buffer[index] == 1)
            {
                real_mines_count++;
            }

            printf("%d", buffer[index]);
        }

        printf("\n");
    }

    printf("Mines: %d\n", real_mines_count);

    return 0;
}