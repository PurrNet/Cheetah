## Exercise the same panel both Godot hosts load, independently of window size and game input.
extends SceneTree


func _initialize() -> void:
	_check.call_deferred()


# A reply long enough for both the transcript and suggestions to scroll.
func dev_console(_line: String, mode: int) -> String:
	if mode == 1:
		return "GiveAmmo(int amount)  Gun_GiveAmmo  [owner]\n".repeat(8)
	if mode == 6:
		return "!amount (int)  Expected a whole number."
	return ""


func _check() -> void:
	var viewport := SubViewport.new()
	viewport.size = Vector2i(1280, 720)
	root.add_child(viewport)
	var console: Variant = load("res://addons/purr/runtime/dev_console.gd").new()
	viewport.add_child(console)
	console._path = "res://.godot/console-layout-test.txt"
	console.setup(self)
	console.toggle()
	await process_frame
	await process_frame
	assert(console._panel.position == Vector2(12, 12))
	assert(console._panel.size.x == 780)
	assert(console._log.size.y == 0)
	assert(console._field.has_focus())
	assert(console._prompt.get_theme_stylebox("panel").border_color == Color("82ebcd"))
	var footer_height: float = console._footer.size.y

	viewport.size = Vector2i(360, 320)
	for i in 64:
		console._append("calc %d" % i, str(i))
	console._field.text = "GiveAmmo [b]bad[/b]"
	console._submit(console._field.text)
	await process_frame
	await process_frame
	assert(console._panel.size.x == 336 and console._panel.size.y <= 296)
	assert(console._footer.size.y > footer_height)
	assert(console._entries.get_child_count() == 64)
	assert(console._entries.get_child(0).get_parsed_text() == "> calc 1\n1")
	var entry := console._entries.get_child(-1) as RichTextLabel
	assert(entry.get_parsed_text().begins_with("> GiveAmmo [b]bad[/b]\n"))
	assert(entry.get_theme_color("default_color") == Color("ffb89a"))
	assert(console._hint.size.y > 0 and console._hint.size.y <= 58)
	assert(console._hint.get_content_height() > console._hint.size.y)
	var bar: VScrollBar = console._log.get_v_scroll_bar()
	assert(bar.value > 0 and bar.value == bar.max_value - bar.page)

	viewport.size = Vector2i(320, 240)
	await process_frame
	await process_frame
	assert(console._panel.size.y <= 216)
	assert(console._log.size.y >= console._hint.size.y and console._hint.size.y > 0)

	var clear := InputEventKey.new()
	clear.pressed = true
	clear.ctrl_pressed = true
	clear.keycode = KEY_L
	assert(console.capture(clear))
	await process_frame
	await process_frame
	assert(console._log.size.y == 0)
	assert(console._field.text == "GiveAmmo [b]bad[/b]")
	console.toggle()
	quit()
