#include <stdio.h>
#include <string.h>

#include "mines.h"

#define WIDTH 5
#define HEIGHT 5

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    
    printf("Hello world\n");

    const char *seed = "seed2";
    double seed_size = sizeof("seed2");

    double width = WIDTH;
    double height = HEIGHT;
    double mine_count = 5;

    double x_pos = 2;
    double y_pos = 2;

    char buffer[WIDTH * HEIGHT];
    double buffer_size = sizeof(buffer);
    memset(buffer, 0, (size_t)buffer_size);

    mines_set_seed(seed, seed_size);
    mines_set_output_buffer(buffer, buffer_size);

    double rc = mines_generate_board(width, height,
                                     mine_count,
                                     x_pos, y_pos);

    printf("rc: %f\n", rc);

    // Print the board
    for (size_t x = 0; x < width; x++)
    {
        for (size_t y = 0; y < height; y++)
        {
            const size_t index = y * height + x;

            printf("%d", buffer[index]);
        }

        printf("\n");
    }

    return 0;
}