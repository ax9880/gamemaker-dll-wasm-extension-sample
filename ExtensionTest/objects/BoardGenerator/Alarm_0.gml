if (self.is_ready)
{
	exit;
}

if (os_type == os_gxgames)
{
	self.is_ready = web_mines_is_ready();
	
	if (self.is_ready)
	{
		show_debug_message("mines.wasm ready");
		
		generate_board();
	}
	else
	{
		show_debug_message("mines.wasm not ready yet");

		alarm[0] = 60;
	}
}
else
{
	self.is_ready = true;
	
	generate_board();
}
