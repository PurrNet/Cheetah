class_name Hero
extends SimulatedIdentity

# Exercises the Godot surface: _ready bindings, ordering, commands, ownership,
# statics, Simulated.view / view_verified, Match time, physics_frame wait, String, Array[T], Dictionary[K, V].

signal damaged(amount: int, note: String, tags: Array[int])

static var collected := 0
static var _local_cache := 0

var hp := 10
var title := "Arena"
var hits: Array[int] = []
var names: Array[String] = ["zeta", "Alpha", "beta"]
var score: Dictionary[int, int] = {}
var opened: Dictionary[int, bool] = {}
var ally: Hero
var paused := false
var path: PackedInt32Array = PackedInt32Array()
static var samples := PackedFloat32Array()


#@on(early_spawned)
func _setup() -> void:
	score[1] = 10
	opened[1] = true


#@on(spawned)
func _begin() -> void:
	collected += 1


#@on(destroyed)
func _gone() -> void:
	collected -= 1


#@on(Simulated.player_joined)
func _joined(player: int) -> void:
	give_ownership(player)


#@simulate @before(Stages.TICK)
func _prep(_delta: float) -> void:
	if Match.tick == 5:
		Match.time_scale = 0.5


#@simulate
func _move(delta: float) -> void:
	var step := Match.delta_time
	position.x += (delta + step) * Match.time_scale
	if ally != null and ally.owner_id == owner_id:
		ally.remove_ownership()
	var s := title.to_upper()
	if s.begins_with("A") and "AR" in s and title < "Zebra":
		hits.append(s.length() + "42".to_int())
	names.sort()
	hits.sort()
	var copy: Array[int] = hits.duplicate()
	if not copy.is_empty():
		var last := copy.pop_back()
		if last in hits:
			score[last] = score.get(last, 0) + 1
	var total := 0
	for k in score:
		total += score[k]
	for n in hits:
		total += n
	if 1 in opened:
		opened.erase(1)
	var ks: Array[int] = score.keys()
	var vs: Array[int] = score.values()
	if ks.size() == vs.size():
		title = str("Score ", total)


#@simulate @after(_move)
func _after_move(_delta: float) -> void:
	if hp <= 0:
		reload()


#@on(damaged)
func _hurt(amount: int, note: String, tags: Array[int]) -> void:
	hp -= amount
	if note.contains("crit") and tags.size() > 0:
		hp -= tags[0]
	Simulated.view(func():
		(get_node("AnimationPlayer") as AnimationPlayer).play("hit")
		if is_owner:
			(get_node("Label") as Label).text = str(hp) + " " + note
	)
	if hp <= 0:
		Simulated.view_verified(func(): (get_node("DeathScreen") as Control).show())


#@command @sender
func pause(sender: int, on: bool) -> void:
	if sender == owner_id:
		paused = on
		Match.time_scale = 0.0 if on else 1.0


#@command @with_ownership
func rename(to: String, nums: Array[int]) -> void:
	title = to
	if nums.size() > 0:
		hits.append(nums[0])


#@command @sender @secret
func whisper(sender: int, what: String) -> void:
	if sender == owner_id:
		title = what


func reload() -> void:
	await get_tree().physics_frame
	await get_tree().create_timer(1.5).timeout
	hp = 10


#@on(damaged) @local
func _flash(_amount: int, _note: String, _tags: Array[int]) -> void:
	_local_cache += 1


#@on(damaged) @local @verified
func _confirm(_amount: int, _note: String, _tags: Array[int]) -> void:
	_local_cache += 2
