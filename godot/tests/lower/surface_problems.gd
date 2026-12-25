class_name SurfaceProblems
extends SimulatedIdentity

static var _local_stat := 0

var hp := 3
var bad_map: Dictionary[float, int] = {}
var other: SurfaceProblems


func _ready() -> void:
	Simulated.on(tick, _step).after(SurfaceProblems).after(_step)
	Simulated.on(spawned, _begin).before(Stages.TICK)
	Simulated.local(tick, _bad_local)
	Simulated.verified(tick, _bad_verified)
	Simulated.on(shown, _bad_shown)
	Simulated.command(reset)
	Simulated.command(bad_cmd).with_ownership()
	if true:
		Simulated.on(tick, _late)


func _step(_delta: float) -> void:
	set_multiplayer_authority(1)
	var a := get_multiplayer_authority()
	owner_id = 1
	if is_owner or mine:
		hp += _local_stat
	Match.delta_time = 0.1
	Session.open()
	Simulated.view(func(): hp = 0)
	Simulated.view(func(x): print(x))
	var untyped_arr: Array = []
	var untyped_dict: Dictionary = {}
	other.set_multiplayer_authority(2)


func _begin() -> void:
	pass


func _late(_delta: float) -> void:
	pass


func _bad_local(_delta: float) -> void:
	pass


func _bad_verified(_delta: float) -> void:
	pass


func _bad_shown() -> void:
	pass


func reset() -> void:
	hp = 3


func bad_cmd(d: Dictionary[int, int]) -> void:
	pass


@rpc("any_peer")
func old_rpc() -> void:
	hp = 0


func bad_wait() -> void:
	await get_tree().process_frame
