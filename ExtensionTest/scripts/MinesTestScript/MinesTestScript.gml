show_debug_message("Mines test script");

// Create random seed
var seed_size = 32;
var seed = buffer_create(seed_size * buffer_s8, buffer_fixed, 1);

buffer_seek(seed, buffer_seek_start, 0);

repeat (seed_size)
{
	buffer_write(seed, buffer_s8, random(255));
}

// Set the seed
mines_set_seed(buffer_get_address(seed), seed_size);

// Board parameters
var width = 5;
var height = 6;
var mine_count = 5;

// Tile clicked by the player
var x_pos = 2;
var y_pos = 3;

// Set the buffer where you receive the generated board
var board_size = width * height;
var board = buffer_create(board_size * buffer_s8, buffer_fixed, 1);

mines_set_output_buffer(buffer_get_address(board), board_size);

// Generate the board
var is_successful = bool(mines_generate_board(width, height, mine_count, x_pos, y_pos));

if (is_successful)
{
	show_debug_message("Board generated successfully");
	
	// TODO: Use the board
	

	var board_string = "";
	var real_mine_count = 0;

	buffer_seek(board, buffer_seek_start, 0);

	repeat (board_size)
	{
		var value = buffer_read(board, buffer_s8);
	
		if (value == 1)
		{
			real_mine_count++;
		}
	
		board_string += string(value);
	}

	show_debug_message(board_string);
	show_debug_message("Real mine count: " + string(real_mine_count));
}
else
{
	show_debug_message("Failed to generate board");
}

buffer_delete(seed);
seed = -1;

buffer_delete(board);
board = -1;