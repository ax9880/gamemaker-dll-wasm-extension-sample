/// @function generate_board(width, height, mine_count, x_pos, y_pos, output_array)
/// @description Generate a Minesweeper board.
/// This function generates a random seed, so call randomise() or random_set_seed() beforehand.
/// @param {Id.Real} width Board width.
/// @param {Id.Real} height Board height.
/// @param {Id.Real} mine_count Mine count. Note that depending on the board size and mine count, the final board may have less mines than this, so you should count them after generating the board.
/// @param {Id.Real} x_pos X coordinate of the first tile selected by the player [0, width - 1]
/// @param {Id.Real} y_pos Y coordinate of the first tile selected by the player [0, height - 1]
/// @param {Bool} is_no_guess True if it should be possible to solve the generated board without guessing.
/// @param {Array} output_array Output array with generated board. Must be empty before calling this function. Its final length will be width*height. 0 = no mine, 1 = mine, starting from the top left. If the function fails, the array will not be modified.
/// @return {Bool} True if board could be generated, false otherwise (for example, some parameters are invalid).
function generate_board(width, height, mine_count, x_pos, y_pos, is_no_guess, output_array)
{
	if (os_type == os_gxgames)
	{
		if (!web_mines_is_ready())
		{
			show_debug_message("Extension not ready yet");
			
			return false;
		}
	}

	show_debug_message("Generating board");
	
	if (array_length(output_array) != 0)
	{
		show_debug_message("Failed to generate board, output array is not empty. Create a new array or clear the current one before calling this function");
		
		return false;
	}
	
	// Create random seed
	var seed_size = 32;
	var seed = buffer_create(seed_size * buffer_s8, buffer_fixed, 1);

	buffer_seek(seed, buffer_seek_start, 0);

	repeat (seed_size)
	{
		buffer_write(seed, buffer_s8, random(255));
	}

	// Set the seed
	if (os_type == os_gxgames)
	{
		// These platform-specific calls could be avoided
		// using a proxy
		web_mines_set_seed(buffer_get_address(seed), seed_size);
	}
	else
	{
		mines_set_seed(buffer_get_address(seed), seed_size);	
	}

	// Set the buffer where you receive the generated board
	var board_size = width * height;
	var board = buffer_create(board_size * buffer_s8, buffer_fixed, 1);

	if (os_type == os_gxgames)
	{
		web_mines_set_output_buffer(buffer_get_address(board), board_size);
	}
	else
	{
		mines_set_output_buffer(buffer_get_address(board), board_size);
	}

	// Generate the board
	var result_code = 0;

	if (os_type == os_gxgames)
	{
		result_code = web_mines_generate_board(width, height, mine_count, x_pos, y_pos, is_no_guess);
	}
	else
	{
		result_code = mines_generate_board(width, height, mine_count, x_pos, y_pos, is_no_guess);
	}

	var is_successful = bool(result_code);

	if (is_successful)
	{
		// Copy the data to the output array
		buffer_seek(board, buffer_seek_start, 0);

		repeat (board_size)
		{
			var value = buffer_read(board, buffer_s8);
			
			array_push(output_array, value);
		}
	}
	else
	{
		show_debug_message("Failed to generate board");
	}
	
	// Clean up
	buffer_delete(seed);
	seed = -1;

	buffer_delete(board);
	board = -1;

	if (os_type == os_gxgames)
	{
		web_mines_free_buffers();
	}
	
	return is_successful;
}
