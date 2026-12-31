class_name RigFighter
extends SimulatedIdentity

@export var weapon: RigBlade
@export var shop: Array[RigBlade]
var ticks := 0
var first := 0
var worth := 0
var sharp: RigBlade
var none := false
var found := 0
var heat := 0
var asked: RigBlade
var extra := 0
var heard: RigBlade   # What this machine heard of


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		first = weapon.damage_at(1)
		var spark: RigSpark = weapon.shot.instantiate()
		add_child(spark)
		heat = spark.heat
		for one in shop:
			if one != null:
				worth += one.damage
		weapon = weapon.next
	if ticks == 10:
		sharp = load("res://tests/resources/data/sword.tres")
		none = _find("nothing") == null
		found = _find("more/axe").damage
	if extra == 0 and ticks % 30 == 0:
		var added := _find("added")
		if added != null:
			extra = added.damage


func _find(id: String) -> RigBlade:
	return load("res://tests/resources/data/%s.tres" % id)


#@command @sender
func pick(blade: RigBlade) -> void:
	asked = blade


# This machine's code
func ask(path: String) -> void:
	Simulated.send_command(pick, [load(path) if path != "" else null])
