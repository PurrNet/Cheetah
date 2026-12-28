<!-- Written by the framework's docs tool from its shared page vr.md: edit that page and write it again, not this file. -->

# VR: a headset and hands

A headset and two hands are a player's input, like a stick or a button: the player's machine says where they are, and the
match hands them to the objects that player owns. Hold each in a `TrackedTransform`, a position and a rotation that are
sent small and that other players see move smoothly.

```gdscript
class_name VrInput
extends SimulatedInput

var head := TrackedTransform.new()                      # where each is in the play area, and how it's turned
var left_hand := TrackedTransform.new()
var right_hand := TrackedTransform.new()
var stick := Vector2.ZERO                               # walks
var turn := 0.0                                         # turns the body
```

## Tell the match where they are

Each frame, a script of your own reads the headset and the hands and sets the input
([Input from your own script](input.md#input-from-your-own-script)).

This one goes on the `XROrigin3D`, over its `XRCamera3D` and its two `XRController3D`:

```gdscript
class_name VrRig
extends XROrigin3D                                      # plain Godot, every frame

static var mine: VrRig
var input := VrInput.new()

@onready var head: XRCamera3D = $Head
@onready var left_hand: XRController3D = $LeftHand
@onready var right_hand: XRController3D = $RightHand


func _ready() -> void:
	mine = self


func _process(_delta: float) -> void:
	input.head = TrackedTransform.new(head.position, head.quaternion)
	input.left_hand = TrackedTransform.new(left_hand.position, left_hand.quaternion)
	input.right_hand = TrackedTransform.new(right_hand.position, right_hand.quaternion)
	input.stick = left_hand.get_vector2("primary")
	input.turn = right_hand.get_vector2("primary").x
	Purr.set_input(input)
```

**Set where they are in the play area, not in the world.** The match knows where the player's body is, and moves it by
the stick, a teleport or a push. A hand set in the world would be where the body was when it was sent, so it would trail
behind a player who walks.

## Move the body and its hands

The avatar walks where the head looks and keeps where its head and hands are, for everyone to see:

```gdscript
class_name VrAvatar
extends SimulatedIdentity

@export var speed := 2.0
var head_at := Vector3.ZERO                             # the match's
var left_at := Vector3.ZERO
var right_at := Vector3.ZERO
var head_turn := Quaternion.IDENTITY
var left_turn := Quaternion.IDENTITY
var right_turn := Quaternion.IDENTITY


func _ready() -> void:
	Simulated.position(head_at)
	Simulated.position(left_at)
	Simulated.position(right_at)
	Simulated.rotation(head_turn)
	Simulated.rotation(left_turn)
	Simulated.rotation(right_turn)
	Simulated.on(tick, _follow)


func _follow(delta: float, input: VrInput) -> void:     # the owner's, on every machine
	quaternion = quaternion * Quaternion(Vector3.UP, -input.turn * PI * 0.5 * delta)
	var walk := quaternion * input.head.rotation * Vector3(input.stick.x, 0.0, -input.stick.y)
	walk.y = 0.0
	position += walk * speed * delta

	head_at = input.head.position
	head_turn = input.head.rotation
	left_at = input.left_hand.position
	left_turn = input.left_hand.rotation
	right_at = input.right_hand.position
	right_turn = input.right_hand.rotation


func _process(_delta: float) -> void:                   # this machine, every frame
	var head: Node3D = $Head                               # three children, the models other players see
	var left_hand: Node3D = $LeftHand
	var right_hand: Node3D = $RightHand
	head.visible = not is_owner
	left_hand.visible = not is_owner
	right_hand.visible = not is_owner
	if is_owner:                                        # you: only where your play area is
		VrRig.mine.global_position = global_position
		VrRig.mine.quaternion = quaternion
		return
	head.position = head_at
	head.quaternion = head_turn
	left_hand.position = left_at
	left_hand.quaternion = left_turn
	right_hand.position = right_at
	right_hand.quaternion = right_turn
```

## Draw your own hands from the headset

Your own hands are drawn from the headset, never from the match. A tick is some 16 ms and the headset draws every 8 to 14,
so hands drawn from the match would lag behind the ones you feel. Put your hand models under the rig's controllers, as
above: they move with your hands every frame, and the avatar only says where the play area is.

The match still has your hands, a tick later. What they do is decided there: what a hand grabs, hits or pushes is the
match's, tested against `leftHand` and `rightHand` in simulated code, so everyone agrees on it.

## What is sent

- **Its position is a tenth of a millimetre and its rotation about a hundredth of a degree.** The match has the rounded
  values on every machine, yours too. A headset and two hands in use take about a third of what the same values take
  as plain vectors and quaternions.
- **On a bad connection it stays where it was last known.** It never goes back to its default as other fields do, so it
  needs no absolute mark. A guess of another player's follows its motion for a moment first and then comes to rest, so a
  moving hand slows down instead of stopping dead.
- **What needn't be exact can be sent coarser**, in metres a step from 0.0001 to 0.1. Its rotation is rounded more too:

```gdscript
class_name BodyInput
extends SimulatedInput

var hips := TrackedTransform.new()


func _init() -> void:
	Simulated.precision(hips, 0.001)                    # a millimetre
```

## What to know

- **A teleport or a snap turn is a press, not a stick.** Send it as a [command](commands.md), or as a bool that a guess
  lets go of at once.
- **The body turns about the middle of the play area.** A player who stands away from it swings around. To turn them where
  they stand, move the body back by as much as the turn moved the head.
- **The hands come from the player's machine**, so a cheater can put them anywhere. Where a hand reaches something that
  matters, check in the match how far it is from the head ([What a cheater can send](input.md#what-a-cheater-can-send)).
- **Anything tracked is the same**: a phone, a gun, a tracker on a foot. Give each a `TrackedTransform`.
