class_name RigFighter
extends SimulatedIdentity

signal picked(blade: RigBlade)

@export var weapon: RigBlade
@export var shop: Array[RigBlade]
@export var kin: RigBlade  # A RigSaber, which is a RigBlade too
var ticks := 0
var first := 0
var worth := 0
var sharp: RigBlade
var none := false
var found := 0
var heat := 0
var asked: RigBlade
var strong := 0
var keen := 0
var plain := 0
var saber: RigSaber
var other := false
var extra := 0
var _heard: RigBlade  # What this machine heard of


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
		strong = kin.strength()
		plain = weapon.strength()
		if kin is RigSaber:
			keen = kin.edge
		other = weapon is RigSaber or (weapon as RigSaber) != null or find_saber("knife") != null
		weapon = weapon.next
	if ticks == 10:
		sharp = load("res://tests/resources/data/sword.tres")
		none = find_blade("nothing") == null
		found = find_blade("more/axe").damage
		saber = find_blade("saber") as RigSaber
	if extra == 0 and ticks % 30 == 0:
		var added := find_blade("added")
		if added != null:
			extra = added.damage


func find_blade(id: String) -> RigBlade:
	return load("res://tests/resources/data/%s.tres" % id)


func find_saber(id: String) -> RigSaber:
	return load("res://tests/resources/data/%s.tres" % id) as RigSaber


#@command @sender
func pick(_sender: int, blade: RigBlade) -> void:
	asked = blade
	picked.emit(blade)


#@on(picked) @local
func _hears(blade: RigBlade) -> void:
	_heard = blade


# This machine's code
func ask(path: String) -> void:
	Simulated.send_command(pick, [load(path) if path != "" else null])
