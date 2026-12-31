class_name BladeFighter
extends SimulatedIdentity

signal swung(blade: Blade, power: int)

const FIRST := preload("res://blade/first.tres")
const RACK: Array[Blade] = [preload("res://blade/first.tres"), preload("res://blade/last.tres")]

class Slot:
	var blade: Blade
	var count := 0

@export var weapon: Blade
@export var shop: Array[Blade]
var bag: Array[Slot] = []
var stock: Dictionary[Blade, int] = {}
var by_id: Dictionary[int, Blade] = {}
var power := 0
var marks: Array[int] = [1, 2]
var kind: Blade.Kind
var id := "axe"
var _look: ShownOnly


#@simulate
func _step(_delta: float) -> void:
	if weapon == null:
		weapon = FIRST
	power = weapon.damage + weapon.damage_at(2) + int(weapon.reach)
	kind = weapon.kind
	if weapon.kind == Blade.Kind.HEAVY:
		power *= Blade.EDGE
	if weapon.set_of != null and weapon.set_of.blades.size() > 1:
		power += weapon.set_of.blades[1].damage
	weapon = load("res://blade/%s.tres" % id)
	var found: Blade = load("res://blade/" + id + ".tres")
	var also := load("res://blade/%s.tres" % id) as Blade
	var both: Array[Blade] = [load("res://blade/%s.tres" % id), RACK[0]]
	if found == also and found != load("res://blade/%s.res" % id):
		shop.append(load("res://blade/%s.tres" % id))
	wield(load("res://blade/%s.tres" % id))
	wield(find_blade("bow"))
	var best := Blade.strongest(shop + both)
	if best and best is Blade and best.last() != FIRST:
		stock[best] = stock.get(best, 0) + 1
		by_id[power] = best
	for one in RACK:
		power += one.damage
	power += weapon.total(marks)
	var slot := Slot.new()
	slot.blade = weapon
	slot.count += 1
	bag.append(slot)
	swung.emit(weapon, power)


func wield(blade: Blade) -> void:
	if not blade:
		return
	weapon = blade


func find_blade(called: String) -> Blade:
	return load("res://blade/%s.tres" % called)


#@command @sender
func pick(_sender: int, blade: Blade) -> void:
	if blade != null and blade in shop:
		weapon = blade


#@on(swung) @local
func _hears(blade: Blade, _power: int) -> void:
	print(blade.title, blade.icon, _look.color)
