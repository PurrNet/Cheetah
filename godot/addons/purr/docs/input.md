<!-- Written by the framework's docs tool from its shared page input.md: edit that page and write it again, not this file. -->

# Input in a simulated game

Your simulated code reads the players' input, and you write no networking for it. Each tick every player's input is
sent. A guest predicts its own movement immediately. If its input arrives after the server ran that
tick, the guest rolls back to the server's result. Keep steering in input. For a one-off request that
can run on a later tick, such as buying an item, send a [command](commands.md) and check the price
and balance when the server runs it.

**A short tap can disappear from the match.** A long guest frame can delay sampling even after
you submit the press. Network delay can also hold up the sample. If the server has already run
every tick of a kick with the button up, the guest may show a kick the server never confirms.
Late samples cannot change those ticks. A tap that [adds up](#adding-up-between-ticks) is in a later
tick instead of being lost. A predicted effect can play more than once during rollback. Count kicks from
match state or [verified events](events.md).

**A held button can also stay down on the server.** If the release arrives late, the server can keep
using the last sample it received. The 0.15 second timeout and the rules for absolute and unpredicted
fields apply when a guest predicts another player's input. They do not expire input on the server.
For one action per press, check for a change from up to down in the match. For an action with a
maximum duration, enforce that limit in match ticks even if the player keeps holding the button.

**A remote hold can flicker or disappear.** When a guest predicts more than 0.15 seconds ahead, the
latest predicted tick can show a release even while incoming samples still say held. If every frame
stays that far ahead, the guest may never see the hold in the predicted view.
Mark a field absolute if retaining the last value suits the game, such as a
selected tool or an aim direction. Count actual releases from verified events.

For example, a raft can stop predicting forward motion but keep showing the paddle stroke.
Copy the same button into an ordinary movement field and an absolute field for the animation.
Drive movement only from the ordinary field. The animation then keeps the last known pose
until the release arrives. If the animation can wait for confirmation, use verified start and
stop events instead of sending a second field.

**A guest's first tick can read false while the button is held.** The server can run the
player's object before it has input for that tick. Until it has a sample, the button reads
false. If the next tick reads true, both a counter starting with `previous = false` and one
that waits for a false tick count a press. They differ only when the first tick reads true.

To ignore a button held through spawn, start with the action disabled in the local controls.
Send false until your own player object is ready and you see the button up on that device.
Then send the button normally. Reset this rule on each spawn. A tap before you enable the
action is ignored too.

A button let go and pressed again before the next sample is two presses: the match reads it up for one tick, and down
in the next. Pressed several times before one sample, it is still one more press.

Keep a kick in input if it only makes sense at the instant of contact. For an action that can wait,
like a survey ping, send one reliable [command](commands.md) per press from the local controls,
as in the cheer example. Check ownership, range and cooldown when the command runs. A delayed
ping then uses the player's position at that later tick.

## Whose input it is

A method that runs for an object reads the input of **the player who owns the object**, on every machine. An object
nobody owns reads **the host's**.

```gdscript
class_name Mover
extends SimulatedIdentity

@export var speed := 5.0


func _ready() -> void:
	Simulated.on(tick, _move)


func _move(delta: float) -> void:                    # reads the owner's actions
	var input := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	position += Vector3(input.x, 0.0, input.y) * speed * delta
```

In a game of one player that is the player's. In a game of several, give each player's object its owner where you
make it. Its children get the same owner ([Owners](spawning.md#its-children-get-the-owner-too)), so a hand or a weapon
under it reads that player's input too:

```gdscript
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _join)


func _join(player: int) -> void:
	for theirs: Mover in Simulated.find_all(Mover):
		if theirs.owner_id == player:
			return                                   # they came back, and still have it

	var body := player_scene.instantiate() as Mover
	body.give_ownership(player)                      # their input moves it
	add_sibling(body)
```

When a player leaves, they let go of everything they held, on that tick: for an object they still own a held key or
button goes up, as if they had released it, and an input's fields are back at their defaults. A field marked
absolute (where they aim, the weapon they chose) keeps its last value, unless it is a button.
To take the object out of the match, see
[Removing it when they leave](spawning.md#removing-it-when-they-leave).

A `_process` reads **this machine's** input, this frame's: it only shows.

A menu button that changes the match sends a command instead: [Commands](commands.md).

## What a cheater can send

A player's machine sends its input, so a changed game can send any number. Every machine repairs what comes in before your
code reads it:

- **Never NaN or infinity**: each becomes 0.
- **Sticks, triggers and keys stay in range**: each axis from -1 to 1, a trigger from 0 to 1.
- **What has no range isn't cut**: how far the mouse moved, where it points, and the camera.

The range is each axis's own. W and D held together are `(1, 1)`, which is longer than 1, so limit the length where
diagonal movement shouldn't be faster. Check rules, like a cooldown or a price, in the match.

**Your own input's fields have no range.** Limit each where you read it.

## Actions, keys and buttons

Make your actions in **Project Settings > Input Map** and read them in a tick, as usual.

```gdscript
class_name Shooter
extends SimulatedIdentity

var shots := 0
var heading := 0.0
var sprinting := false


func _ready() -> void:
	Simulated.on(tick, _aim)


func _aim(_delta: float) -> void:
	var turn := Input.get_axis("move_left", "move_right")
	heading -= turn * 0.05
	if Input.is_action_just_pressed("fire"):
		shots += 1
	sprinting = Input.is_key_pressed(KEY_SHIFT)
```

| You write | The match reads |
|---|---|
| `Input.is_action_pressed("fire")`, `is_action_just_pressed`, `is_action_just_released` | the action held, going down this tick, going up this tick |
| `Input.get_action_strength("fire")`, `get_action_raw_strength` | how far the action is pressed, `0` to `1`, past its deadzone (raw: without it) |
| `Input.get_axis("left", "right")`, `Input.get_vector("left", "right", "up", "down")` | as Godot's: two actions' strengths as a number; four as a vector with one round deadzone, the one given or the four actions' average |
| `Input.is_key_pressed(KEY_W)`, `Input.is_physical_key_pressed(KEY_W)` | that key held; `KEY_SHIFT`, `KEY_CTRL` and `KEY_ALT` are either side's |
| `Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT)` | that mouse button held: `LEFT`, `RIGHT`, `MIDDLE`, `XBUTTON1` or `XBUTTON2` |

An action is named with a string written there, `Input.is_action_pressed("jump")`, and one the Input Map doesn't have
is refused (`PGD0027`), with where to add it. So is one bound only to what the match can't read (the mouse wheel), and
`is_action_just_pressed` or `is_action_just_released` of one bound only to a stick or trigger, which has no tick it goes
down in. A key or a mouse button is Godot's constant written there (`PGD0024`). Another `Input` method is refused
(`PGD0025`): read an action, an axis, a vector or a key instead.

## The camera and the pointer

```gdscript
class_name Aimer
extends SimulatedIdentity

var target := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _aim)


func _aim(_delta: float) -> void:
	var camera := get_viewport().get_camera_3d()
	var mouse := get_viewport().get_mouse_position()
	var from := camera.project_ray_origin(mouse)
	var to := from + camera.project_ray_normal(mouse) * 100.0
	var space := get_world_3d().direct_space_state
	var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(from, to))
	if hit:
		target = hit.position
```

**In simulated code, the viewport's camera is the camera of the player who owns the node**, on that player's machine,
and the viewport's mouse position is that player's pointer. What your code asks of them (a ray through the pointer, a
place in the world under it, a fraction of the screen) is worked out on the owner's machine every frame and sent as
the owner's input. Every other machine uses what the owner's machine sent, so the node aims the same way everywhere.
A query after it is the match's own, on the match's bodies. A node nobody owns reads the host's camera.

This works for an expression made of the viewport's camera, the pointer, the screen's size, what a camera works out,
the camera's own numbers (its field of view, a 2D camera's zoom), numbers and Godot's vector math. Keep the answer in
a local and use it as you like. You add nothing to your scene for it, and it works the same in an exported game. The
same expression written twice is sent once.

Make the camera that shows the player's view current. In a scene with none the values are zero, and the Output panel
says so once.

On a delayed join, the server can run the player's first ticks before receiving any camera input.
Even with a current camera, the ray direction can then be zero. If you save the first aim,
wait for a nonzero direction before setting the flag that marks it as recorded. The ray origin
alone cannot tell you when to start because a camera can be at the world origin.

| What you ask | Written |
|---|---|
| The camera and the pointer | `get_viewport().get_camera_3d()`, `get_viewport().get_mouse_position()` |
| The screen's size | `get_viewport().get_visible_rect().size`, `get_viewport_rect().size` |
| What a camera works out | `project_ray_origin`, `project_ray_normal`, `project_position`, `unproject_position`, `is_position_behind`, a 2D camera's `get_screen_center_position` |
| The camera's numbers | `fov`, `zoom` |
| The pointer in the 2D world | `get_global_mouse_position()`, through the owner's `Camera2D` |

**Refused, with what to write instead:**

- **A pixel place kept in a variable of the node** (`at = get_viewport().get_mouse_position()`): another player's
  screen is another size. Keep what it means: a place in the world (`camera.project_position(mouse, 10.0)`), a ray, or
  a fraction of the screen (`mouse / get_viewport().get_visible_rect().size`). A pixel place kept in a local is fine.
- **Something the match holds, asked of the camera** (`camera.unproject_position(position)`): the owner's machine
  works the camera out before the tick, so it can only be asked of numbers and of what the camera and the pointer say.
  Ask it of the world place the other way around, or show it in a view.
- **Godot's own members of the camera node** (`camera.global_position`): the camera is the player's machine's. Use
  what it works out (`project_ray_origin`), or read it in a view.
- **In a handler of the whole match** (`Simulated.player_joined`), **after an `await`**, and **in a command**: none is
  one player's tick. Ask the camera in a tick, or where you send the command, and pass the answer.

## Input from your own script

When a value is worked out by your own code (mouse look with your own smoothing, an on-screen joystick, an aim
assist), that code sets the input itself:

Say what the input holds in a script of its own:

```gdscript
class_name Aim
extends SimulatedInput

var yaw := 0.0
var move := Vector2.ZERO
var jump := false


func _init() -> void:
	Simulated.absolute(yaw)                             # where they face: a guess keeps it
	Simulated.dont_extrapolate(jump)                    # a guess lets go of it at once
```

A plain script fills one and hands it over each frame:

```gdscript
extends Node                                            # plain Godot, every frame

var aim := Aim.new()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		aim.yaw -= event.relative.x * 0.005


func _process(_delta: float) -> void:
	aim.move = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	aim.jump = Input.is_action_pressed("ui_accept")
	Purr.set_input(aim)
```

Simulated code takes it as a parameter:

```gdscript
class_name Walker
extends SimulatedIdentity

@export var speed := 5.0
var jumps := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float, aim: Aim) -> void:             # the owner's, on every machine
	var facing := Quaternion(Vector3.UP, aim.yaw)
	position += facing * Vector3(aim.move.x, 0.0, aim.move.y) * speed * delta
	quaternion = facing
	if aim.jump:
		jumps += 1
```

A handler of the node's own signals takes it the same way, after the signal's own parameters, and either can hand it on
to a helper. The input's own functions can be called too, if all they read is its fields.

A headset, a hand or anything else that's tracked goes in a `TrackedTransform`: [VR](vr.md).

### Adding up between ticks

Frames and ticks don't line up: a tick can cover several frames, and a frame several ticks. That matters for what
**happened** in a frame: how far the mouse moved, how many steps the wheel turned, a tap. Mark such a field
`Simulated.accumulate`. Each time you set the input it's added to what waits, the next tick takes the whole sum, and the tick
after that has zero (`false` for a bool). So give it what is new in this frame, and never keep a total or reset one.

```gdscript
class_name TurretInput
extends SimulatedInput

var turn := 0.0
var fire := false


func _init() -> void:
	Simulated.accumulate(turn)                          # how far, since the last tick
	Simulated.accumulate(fire)                          # true in one tick
```

`Purr.set_input` takes what is in such a field and leaves zero in your object, so you only ever add to it:

```gdscript
extends Node                                            # plain Godot, as each event comes

var input := TurretInput.new()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		input.turn -= event.relative.x * 0.1
	if event.is_action_pressed("ui_accept"):
		input.fire = true
	Purr.set_input(input)
```

The simulation has a say in how far it turns:

```gdscript
class_name Turret
extends SimulatedIdentity

var yaw := 0.0
var shots := 0


func _ready() -> void:
	Simulated.on(tick, _aim)


func _aim(_delta: float, input: TurretInput) -> void:
	yaw += clampf(input.turn, -4.0, 4.0)                # no faster than 4 degrees a tick
	quaternion = Quaternion(Vector3.UP, deg_to_rad(yaw))
	if input.fire:
		shots += 1
```

For plain mouse look, keep sending where they face, marked absolute, as above. An input that comes late then costs
nothing, as the next one says it all. Adding up is for taps, and for movement the simulation has a say in: a turn limit,
recoil, a weapon that is heavy to swing.

### Several inputs

A game can have as many inputs as it has things to say: how a player moves in one, where they aim in another. Each is set
on its own, by whichever of your scripts knows it, and setting one leaves the others as they were.

Each is a script of its own, here how they move:

```gdscript
class_name MoveInput
extends SimulatedInput

var direction := Vector2.ZERO
var jump := false
```

And where they aim:

```gdscript
class_name AimInput
extends SimulatedInput

var yaw := 0.0
var fire := false


func _init() -> void:
	Simulated.absolute(yaw)
```

Simulated code takes those it wants, in any order:

```gdscript
class_name Hover
extends SimulatedIdentity

var shots := 0


func _ready() -> void:
	Simulated.on(tick, _move)
	Simulated.on(tick, _shoot)


func _move(delta: float, move: MoveInput) -> void:      # only how they move
	position += Vector3(move.direction.x, 0.0, move.direction.y) * 5.0 * delta


func _shoot(_delta: float, aim: AimInput, move: MoveInput) -> void:  # both
	quaternion = Quaternion(Vector3.UP, aim.yaw)
	if aim.fire and not move.jump:
		shots += 1
```

Each tick sends the inputs simulated code takes, all in one message of about 1 KB at most. One that nothing takes isn't sent.

### What to know

- **The last value you set is what every tick sends**, until you set another. So set totals (the yaw). What the mouse
  moved this frame goes in a field that [adds up](#adding-up-between-ticks).
- **What adds up is in exactly one tick.** When a player's input comes too late for its tick, that tick has zero in the
  field, and one of the player's next inputs has what it missed. It's the same for what the mouse and its wheel moved
  when simulated code reads them itself. A bool is true if any of them was. A field with limits
  (`[Clamp(-30, 30)]`) holds a tick's sum to them, and what is over is gone. What you set before the match started
  isn't in it.
- **A bool that belongs to a number needs care.** The bool stays true until it's sampled and the number is the last
  you set, so `place = true` with `slot = 2` in one frame and `slot = 5` in the next sends the tap with slot 5. Send
  the two together as a [command](commands.md), or change the number only once the tap has been sampled.
- **During a match, a bool stays true until sampled locally.** A sample belongs to a tick. If your
  player object spawns later, it cannot read that earlier sample. To accept a tap during loading,
  keep it in your local controls until your own player object is ready, then submit it once.
  Clear the pending tap if you leave. To test startup, log the value on the object's first tick
  as well as the frame when you pressed the button.
- An input holds numbers, bools, vectors and enums. Simulated code can still read the devices beside it.
- **A guest predicts other players' input** from their last samples so their objects move on without waiting.
  A guess keeps each field for 0.15 seconds and then lets it go back to its default, as if they let go. A field that
  says where or which (where they face, a weapon chosen) is marked absolute, and a guess keeps it however long it goes
  on. One that a guess should let go of at once (a jump button, so it isn't held down for others) is marked not to
  extrapolate. One that adds up has zero in a guess.

- The first local sample uses the values still held when the match starts. A press released in
  the menu before the match starts does not carry over. A tap during connection can reach a
  tick before the first frame showing your player.

- A field can be a node of the match too (`var target: Player`), and one whose name starts with `_` stays on this machine.
- `Purr.set_input` with an input the running game doesn't have returns `false`, and the Output panel says which one it has.

## Where the simulation differs

- **A tick, not a frame.** A key going down is true for one tick. A tap between ticks reaches the next local sample. A key
  let go and pressed again between two ticks goes up in the first and down in the second.
- **Whose input.** In your engine, input is this machine's. In simulated code it is the owner's, on every machine.
- **Losing the focus lets go.** When the game's window loses the focus, every key, mouse button and pad button that is
  held goes up, and stays up until the player presses it again.

- **One pad a machine.** A second gamepad on one machine isn't read.
