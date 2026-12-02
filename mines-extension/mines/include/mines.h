#ifndef PUZZLES_MINES_H
#define PUZZLES_MINES_H

#include "export.h"

/*
@description Set the seed used to generate the board. Call this every time before you generate a board.
@param {Pointer} seed_address Seed buffer address. The buffer must be buffer_s8 type. This buffer must be kept alive until after you generate a board.
@param {Id.Real} seed_size Seed size.
*/
EXPORT void mines_set_seed(const char *seed, double seed_size);

/*
@description Set the output buffer where the board is generated. Call this before you generate a board the first time, and if the board sizes changes, you must call this again with a new buffer.
@param {Pointer} buffer_address Board buffer address. The buffer must be buffer_s8 type. This buffer must be kept alive until after you generate a board.
@param {Id.Real} buffer_size Buffer size.
*/
EXPORT void mines_set_output_buffer(char *buffer, double buffer_size);

/*
@description Generate a Minesweeper board.
Set the seed and output board before calling this function. After doing so, you may clear the seed and output buffers.
@param {Id.Real} width Board width.
@param {Id.Real} height Board height.
@param {Id.Real} mine_count Mine count. Note that depending on the board size and mine count, the final board may have less mines than this, so you should count them after generating the board.
@param {Id.Real} x_pos X coordinate of the first tile selected by the player [0, width - 1]
@param {Id.Real} y_pos Y coordinate of the first tile selected by the player [0, height - 1]
@param {Bool} is_no_guess True if it should be possible to solve the generated board without guessing.
@return {Bool} True if board could be generated, false otherwise (for example, some parameters are invalid).
*/
EXPORT double mines_generate_board(double width, double height,
                                   double mine_count,
                                   double x_pos, double y_pos,
                                   double is_no_guess);

#endif /* PUZZLES_MINES_H */
