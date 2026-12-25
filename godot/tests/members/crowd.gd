class_name Crowd
extends SimulatedIdentity

# Test-only: makes a crowd of simulated nodes and tells it what to do (play.gd measures what showing it costs)

@export var member_scene: PackedScene
@export var viewer_scene: PackedScene
@export var keeper_scene: PackedScene
var made := 0
var churning := false


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.command(fill).with_sender()
	Simulated.command(order).with_sender()


# `count` more members, a hundred a row, or as many viewers or keepers
func fill(_sender: int, count: int, viewers: bool, keepers: bool) -> void:
	for i in range(count):
		if viewers:
			var viewer := viewer_scene.instantiate() as Viewer
			viewer.number = made
			viewer.position = Vector3(made % 100 * 2.0, 0.0, 20.0 + made / 100 * 2.0)
			add_sibling(viewer)
			made += 1
		elif keepers:
			var keeper := keeper_scene.instantiate() as Keeper
			keeper.number = made
			keeper.position = Vector3(made % 100 * 2.0, 0.0, 20.0 + made / 100 * 2.0)
			add_sibling(keeper)
			made += 1
		else:
			add()


func add() -> void:
	var member := member_scene.instantiate() as Member
	member.number = made
	member.position = Vector3(made % 100 * 2.0, 0.0, 20.0 + made / 100 * 2.0)
	add_sibling(member)
	made += 1


# One in `walk` of them walks (0: none), one in `shout` sends an event a tick and one in `beat` changes a field whose
# change it hears. `churn`: one comes and one goes a tick
func order(_sender: int, walk: int, shout: int, beat: int, churn: bool) -> void:
	churning = churn
	for member: Member in Simulated.find_all(Member):
		member.walking = walk > 0 and member.number % walk == 0
		member.shouting = shout > 0 and member.number % shout == 0
		member.beating = beat > 0 and member.number % beat == 0


func _step(_delta: float) -> void:
	if not churning:
		return
	add()
	var leaves := made - 5000
	for member: Member in Simulated.find_all(Member):
		if member.number == leaves:
			member.queue_free()
