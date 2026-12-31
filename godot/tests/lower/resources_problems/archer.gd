class_name BowArcher
extends SimulatedIdentity

@export var bow: Bow
@export var long: LongBow
var id := "x"
var count := 0


#@simulate
func _step(_delta: float) -> void:
	bow.damage = 2
	bow.damage += 1
	bow.icon.get_width()
	count = bow.by_name.size()
	count = bow.loose.size()
	print(bow.kin)
	count = bow.warm
	count = bow.worn
	count = bow._mine
	count = bow.nothing
	count = bow.aim()
	bow.wear()
	count = bow.swing()
	bow = Bow.new()
	bow = bow.duplicate()
	bow = load("res://bow/missing.tres")
	bow = load("res://sound/one.tres")
	bow = load(count)
	count = load("res://bow/%s.tres" % id).damage
	bow = 3
	count = bow
	count = bow.bolts
	count = bow.split()
	var red := bow as RedBow
	count = red.split()
	red.bolts = 3
	count = red.arrows
