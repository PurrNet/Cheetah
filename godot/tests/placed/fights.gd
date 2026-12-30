## A system of .purr components, and what this machine hears and draws of them
class_name PlacedFights extends SimulatedSystem

static var _hurt := {}     # [old, now] of the last change, by the component
static var _drawn := {}
static var _blows := {}    # the last blow of each component
static var _over := []


#@simulate
static func _rest(_delta: float, p: Duel.Player, s: Spin) -> void:
	p.seen.clear()
	if s.speed > 0.0:
		p.seen.append(p.target)


#@on(Duel.Player.hit)
static func _on_hit(damage: int, _by: Node, worn: Duel.Stats, p: Duel.Player) -> void:
	if damage > 0 and worn.inner.small > 0:
		p.struck += 1


#@on(Duel.Player.hit) @local
static func _on_blow(damage: int, by: Node, worn: Duel.Stats, p: Duel.Player) -> void:
	_blows[p] = [damage, by, worn]


#@on(Duel.round_over) @local
static func _on_over(number: int, scores: Array[int]) -> void:
	_over.append([number, scores])


#@on_changed(health) @local
static func _on_hurt(old: int, now: int, p: Duel.Player) -> void:
	_hurt[p] = [old, now]


static func _process(_delta: float, p: Duel.Player) -> void:
	_drawn[p] = p.health
