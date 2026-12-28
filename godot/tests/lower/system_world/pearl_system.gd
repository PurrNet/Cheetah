class_name PearlSystem
extends SimulatedSystem


#@on(Events.tinted)
static func _deal(player: int, nacre_tone: int, core_tone: int, pearl: Pearl, nacre: NacreLayer, core: CoreLayer) -> void:
	if pearl.owner_id == player:
		nacre.tone = nacre_tone
		core.tone = core_tone


#@on(Simulated.player_left)
static func _release(player: int, pearl: Pearl) -> void:
	if pearl.owner_id == player:
		pearl.remove_ownership()
