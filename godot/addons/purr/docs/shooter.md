<!-- Written by the framework's docs tool from its shared page shooter.md: edit that page and write it again, not this file. -->

# A whole small game: an arena shooter

Players who move with WASD, shoot with Space, take 3 hits and come back at their spawn point, a score for each, a
HUD and a burst of particles where a shot lands. Four scripts and a scene. Each part says which rule of simulated
code it shows. [Testing it](testing.md) plays it in a test.

## The player

```gdscript
class_name Player
extends Target

@export var speed := 6.0
@export var shot_scene: PackedScene
var facing := Vector3.FORWARD
var spawn_point := Vector3.ZERO


func _ready() -> void:
	Simulated.on(early_spawned, _begin)
	Simulated.on(tick, _control)
	Simulated.on(tick, _respawn)


# Where it was made (by the spawner, or placed in a scene): where it comes back to
func _begin() -> void:
	spawn_point = position


# Once a tick, on every machine, with the keys of the player who owns this node
func _control(_delta: float) -> void:
	var move := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	var direction := Vector3(move.x, 0.0, move.y)
	linear_velocity = direction * speed
	if direction != Vector3.ZERO:
		facing = direction.normalized()

	if Input.is_action_just_pressed("fire"):
		var shot := shot_scene.instantiate() as Shot
		shot.position = position + facing
		shot.direction = facing
		shot.shooter = self
		add_sibling(shot)


# Once a tick, for every player: back to the spawn point at 0 health
func _respawn(_delta: float) -> void:
	if health > 0:
		return
	health = 3
	position = spawn_point
	Simulated.snap(self)    # shown there at once, not gliding across the arena
```

- **Every field is the match's**: health, score, where it faces. They are the same on every machine and rolled back
  with the match.
- **An object is shown gliding** from where it was to where the match has it, between ticks. A jump (a respawn, a
  teleport) is shown at once with `Simulated.snap(self)`.

What a shot can hit is the player's base class, in a script of its own:

```gdscript
class_name Target
extends SimulatedRigidBody3D

var health := 3
var score := 0


# Called by a shot that hit this one, inside the tick: whether the hit knocked it out
func take_hit() -> bool:
	health -= 1
	return health == 0
```

The player names `Shot`, so the shot names `Target` and not `Player`. On Windows, Godot can crash as it closes when two
scripts name each other ([Testing](testing.md)).

- **A function like `take_hit`** is called on another simulated node as in GDScript, typed with its class
  (`(body as Target).take_hit()`): it runs inside the tick and changes that node there.
- **Input is the keys of the player who owns the node** (`give_ownership`): each machine steers its own player, and
  the server runs everyone's. A node nobody owns reads the server's player.
- **`Input.is_action_just_pressed`** is one tick's press, however long the key is held. The actions are the project's
  Input Map.
- **A simulated node is made with `instantiate()` and `add_sibling`**, and its values are set on the lines between.

## The shot

```gdscript
class_name Shot
extends SimulatedArea3D

@export var speed := 12.0
@export var hit_effect: PackedScene     # a particle scene: only shown, never part of the match
var age := 0.0
var direction := Vector3.FORWARD
var shooter: Target


func _ready() -> void:
	Simulated.on(tick, _fly)
	Simulated.on(body_entered, _touched)


func _fly(delta: float) -> void:
	position += direction * speed * delta
	age += delta
	if age >= 2.0:
		queue_free()


func _touched(body: Node3D) -> void:
	if body == shooter:
		return
	if body is Target and (body as Target).take_hit() and shooter != null:
		shooter.score += 1
	var point := position
	Simulated.view(func(): _burst(point))
	queue_free()


func _burst(at: Vector3) -> void:
	var burst := hit_effect.instantiate() as Node3D
	burst.position = at
	add_sibling(burst)
```

- **`Simulated.view(func(): ...)`** is what only this machine shows: each machine makes the particles once, after the tick has
  run there. What the lambda reads of the match (`point`) is copied at that line. See [Effects](effects.md).
- **`queue_free()`** takes the shot out of the match on every machine.

- **The match's physics** says what the shot touches: the players' capsules here, where the match has them. See
  [Physics](physics.md).

## Making a player for each person

```gdscript
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _join)
	Simulated.on(Simulated.player_left, _leave)


func _join(player: int) -> void:
	for theirs: Player in Simulated.find_all(Player):
		if theirs.owner_id == player:
			return   # They came back, and still have it

	var body := player_scene.instantiate() as Player
	body.position = spawn_point(joined)
	body.give_ownership(player)
	add_sibling(body)
	joined += 1


func _leave(player: int) -> void:
	for body: Player in Simulated.find_all(Player):
		if body.owner_id == player:
			body.queue_free()


# The arena's four corners, in the order players join
func spawn_point(i: int) -> Vector3:
	var x := -6.0 if i % 2 == 0 else 6.0
	var z := -6.0 if i % 4 < 2 else 6.0
	return Vector3(x, 1.0, z)
```

- **A player joining is an event of the match**: its handler runs on every machine as someone joins, the host too, as
  Play starts. Someone who comes back joins again, so it looks for a player of theirs first: a match loaded from a
  checkpoint still has it.
- **`give_ownership(player)`** makes the new player theirs: the player's tick then runs with their input.
- **`Simulated.find_all(T)`** is every player in the match, in the same order on every machine.

## The HUD

```gdscript
extends CanvasLayer

@export var scores: Label
@export var health: Label


func _process(_delta: float) -> void:
	var text := ""
	for p: Player in Simulated.find_all(Player):
		text += "Player %d: %d\n" % [p.owner_id, p.score]
		if p.is_owner:
			health.text = "Health: %d" % p.health
	scores.text = text
```

Plain code reads the match's objects as this frame shows them, and changes nothing of the match. `is_owner` is
true for the player this machine steers.

## The scene

1. **The actions**: in **Project Settings > Input Map**, add `move_left`, `move_right`, `move_forward` and
   `move_back` (A, D, W, S) and `fire` (Space).
2. **The shot**: an `Area3D` with the shot's script, a `CollisionShape3D` (a sphere of radius 0.2) and a small
   `MeshInstance3D`. Set **Hit Effect** to a scene of a short `GPUParticles3D` (**One Shot** on, **Emitting** on).
   Save it as `shot.tscn`.
3. **The player**: a `RigidBody3D` with the player's script and **Lock Rotation** on, a `CollisionShape3D` (a capsule)
   and a `MeshInstance3D` (a capsule). Set **Shot Scene** to `shot.tscn`. Save it as `player.tscn`.
4. **The arena**: the main scene, a `Node3D` with a floor (a `StaticBody3D` with a box shape and a mesh), a camera,
   a light, and a `Node3D` with the spawner's script, its **Player Scene** set to `player.tscn`.
5. **The HUD**: a `CanvasLayer` with two `Label`s and the HUD's script, its **Scores** and **Health** set to them.
6. Press Play: you are a capsule, WASD moves it and Space shoots. Others join as
   [Getting started](getting-started.md) says.
