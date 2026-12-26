class_name War
extends SimulatedSystem
static func _ready() -> void:
	Simulated.on(Simulated.tick, step)
static func step(troop: Troop) -> void:
	for u in troop.units:
		u.hp -= 1
	for i in range(troop.units.size() - 1, -1, -1):
		if troop.units[i].hp <= 0:
			troop.units.remove_at(i)
	if troop.units.size() > 0:
		hit(troop.units[0], 2)
		var u := troop.units[0]
		Simulated.view(func(): print(u.hp, troop.units.size()))
static func hit(u: Troop.Unit, by: int) -> void:
	u.hp -= by
