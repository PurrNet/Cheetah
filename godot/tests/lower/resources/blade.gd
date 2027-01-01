class_name Blade
extends Resource
## A Resource of the project's: each of its files is a row that every machine has

enum Kind { LIGHT, HEAVY = 4 }

const EDGE := 2
const OWN_COLOR := Color.RED

signal bent

@export_group("Numbers")
@export var damage := 1
@export_range(0.0, 5.0) var reach := 1.5:
	set(value):
		reach = maxf(value, 0.0)
@export var title := ""
@export var kind := Kind.LIGHT
@export var upgrades: Array[int] = []
@export var next: Blade
@export var set_of: BladeSet
@export var shot: PackedScene
@export var icon: Texture2D      # Godot's own: this machine's code alone reads it
@export var by_name: Dictionary  # ...and what a row can't hold, which nothing simulated reads
var worn := 0
var _cache := {}
static var made := 0


func damage_at(level: int) -> int:
	if level < upgrades.size():
		return base_damage() + upgrades[level]
	return base_damage() * EDGE


func base_damage() -> int:
	return self.damage


func total(marks: Array[int]) -> int:
	return damage + marks.size() + marks[0]


func last() -> Blade:
	return next.last() if next != null else self


static func strongest(all: Array[Blade]) -> Blade:
	var best: Blade = null
	for one in all:
		if one and (not best or one.damage > best.damage):
			best = one
	return best


func draw_icon(on: CanvasItem) -> void:
	on.draw_texture(icon, Vector2.ZERO)
