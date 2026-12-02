alarm[0] = 1

function generate_board()
{
	// Board parameters
	var width = 5;
	var height = 6;
	var mine_count = 5;

	// Tile clicked by the player
	var x_pos = 2;
	var y_pos = 3;
	
	var is_no_guess = true;
	
	var output_array = []
	
	var is_successful = generate_board(width, height, mine_count, x_pos, y_pos, is_no_guess, output_array);
	
	if (!is_successful)
	{
		// Try again / check parameters / check if extension is ready
		return;	
	}
	
	var board_string = "";
	var real_mine_count = 0;
	
	for (var i = 0; i < array_length(output_array); i += 1)
	{
		var value = array_get(output_array, i);
	
		if (value == 1)
		{
			real_mine_count++;
		}
	
		board_string += string(value);
		
		if (i + 1 < array_length(output_array) and (i + 1) % width == 0)
		{
			board_string += "\n";
		}
	}
	
	show_debug_message("Board:\n" + board_string);
	show_debug_message("Real mine count: " + string(real_mine_count));
}