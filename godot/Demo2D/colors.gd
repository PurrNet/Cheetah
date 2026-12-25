class_name Colors
extends Object

# Player colours and their names, by join order. Used by the views and the panel.

static func of(number: int) -> Color:
	match number % 4:
		0: return Color(0.2, 0.5, 1.0)
		1: return Color(1.0, 0.35, 0.25)
		2: return Color(0.3, 0.85, 0.35)
	return Color(1.0, 0.8, 0.2)


static func name_of(number: int) -> String:
	match number % 4:
		0: return "Blue"
		1: return "Red"
		2: return "Green"
	return "Yellow"
