if (self.is_ready)
{
	exit;
}

if (os_type == os_gxgames)
{
	self.is_ready = web_mines_is_ready();
}
else
{
	self.is_ready = true;
}

// Continuously check if the extension is ready
if (!self.is_ready)
{
	show_debug_message("Mines extension not ready yet");

	alarm[0] = 60;
	
	exit;
}

show_debug_message("Mines extension ready");

// Generate a board
self.generate_board();
