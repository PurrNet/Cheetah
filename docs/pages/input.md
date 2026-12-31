---
title: Input in a simulated game
features: [input-devices]
---

Your simulated code reads the players' input, and you write no networking for it. Each tick every player's input is
sent. A guest predicts its own movement immediately. If its input arrives after the server ran that
tick, the guest rolls back to the server's result. Keep steering in input. For a one-off request that
can run on a later tick, such as buying an item, send a [command](commands.md) and check the price
and balance when the server runs it.

**A press that reaches the match too late still counts, a moment later.** A long frame or a slow
connection can hold up a short tap until the match has run all its ticks with the button up. The
button is then pressed again for one tick, in one of that player's next inputs, so the match has the
tap once. It goes with the rest of that input: the player's aim by then, not the one they had. A
press from more than a second ago is dropped. This holds for each bool of an input and each key or
button simulated code reads. One marked absolute says what is, so it isn't pressed again, and one that
[adds up](#adding-up-between-ticks) is in a later tick anyway. The player who pressed it may see their
kick start, stop and start again. Count kicks from match state or [verified events](events.md).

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

```csharp unity
public class Turret : SimulatedIdentity
{
    public float speed = 90f;

    [Simulate]
    void OnTick()                                    // reads the owner's keys, mouse and camera
    {
        transform.Rotate(0f, Input.GetAxisRaw("Horizontal") * speed * Match.deltaTime, 0f);
    }
}
```

```gdscript godot file=mover.gd
class_name Mover
extends SimulatedIdentity

@export var speed := 5.0


#@simulate
func _move(delta: float) -> void:                    # reads the owner's actions
	var input := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	position += Vector3(input.x, 0.0, input.y) * speed * delta
```

```csharp godot-csharp file=Mover.cs
public partial class Mover : SimulatedIdentity
{
    [Export] public float Speed = 5f;

    [Simulate]
    void Move()                                      // reads the owner's actions
    {
        Vector2 input = Input.GetVector("move_left", "move_right", "move_forward", "move_back");
        Position += new Vector3(input.X, 0f, input.Y) * Speed * Match.DeltaTime;
    }
}
```

```ts web file=mover.ts
import { Match, simulate, Simulated, Vec3 } from "@purrnet/cheetah";
import { Controls } from "./controls.js";

export class Mover extends Simulated {
    speed = 5;

    @simulate move(controls: Controls) {             // the owner's input
        this.position = this.position.add(new Vec3(controls.move.x, 0, -controls.move.y).scale(this.speed * Match.deltaTime));
    }
}
```

```cpp unreal file=Turret.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Turret.generated.h"

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Speed = 90;

	SIMULATE(WithOwner) void Turn()                      // reads the owner's keys, mouse and camera
	{
		const float Way = Input::IsKeyDown(EKeys::D) - Input::IsKeyDown(EKeys::A);
		AddActorWorldRotation(FRotator(0, Way * Speed * Match::DeltaTime(), 0));
	}
};
```

:::web
A method of yours that `move` calls takes `controls` as a parameter too: `this.steer(controls)`.
:::

In a game of one player that is the player's. In a game of several, give each player's object its owner where you
make it. Its children get the same owner ([Owners](spawning.md#its-children-get-the-owner-too)), so a hand or a weapon
under it reads that player's input too:

```csharp unity
public class Spawner : SimulatedIdentity
{
    public Turret turretPrefab;

    [On<Events.PlayerJoined>]
    void AddPlayer(Events.PlayerJoined joined)
    {
        foreach (var theirs in FindAll<Turret>())
            if (theirs.owner == joined.player) return;   // they came back, and still have it

        var turret = Instantiate(turretPrefab);
        turret.GiveOwnership(joined.player);         // their input turns it
    }
}
```

```gdscript godot file=spawner.gd
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene


#@on(Simulated.player_joined)
func _join(player: int) -> void:
	for theirs: Mover in Simulated.find_all(Mover):
		if theirs.owner_id == player:
			return                                   # they came back, and still have it

	var body := player_scene.instantiate() as Mover
	body.give_ownership(player)                      # their input moves it
	add_sibling(body)
```

```tscn godot support file=player.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://mover.gd" id="1"]

[node name="Player" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://spawner.gd" id="1"]
[ext_resource type="PackedScene" path="res://player.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Spawner" type="Node3D" parent="."]
script = ExtResource("1")
player_scene = ExtResource("2")
```

```csharp godot-csharp file=Spawner.cs
public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;

    [On<Events.PlayerJoined>]
    void AddPlayer(Events.PlayerJoined joined)
    {
        foreach (var theirs in FindAll<Mover>())
            if (theirs.OwnerId == joined.Player) return;   // they came back, and still have it

        var body = PlayerScene.Instantiate<Mover>();
        body.GiveOwnership(joined.Player);           // their input moves it
        AddSibling(body);
    }
}
```

```ts web file=spawner.ts
import { Events, on, Simulated, Vec3 } from "@purrnet/cheetah";
import { Mover } from "./mover.js";

export class Spawner extends Simulated {
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Mover.findAll())
            if (theirs.owner === e.player) return;                  // they came back, and still have it

        Mover.spawn({ position: Vec3.zero, owner: e.player });      // their input moves it
    }
}
```

```cpp unreal file=TurretSpawner.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Turret.h"
#include "TurretSpawner.generated.h"

UCLASS()
class ATurretSpawner : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TSubclassOf<ATurret> TurretClass;

	ON(PlayerJoined) void AddPlayer(FPlayerID Player)
	{
		for (ATurret* Theirs : Match::FindAll<ATurret>())
		{
			if (Theirs->OwnerId == Player) return;       // they came back, and still have it
		}

		ATurret* Turret = Match::Spawn(TurretClass, GetActorLocation(), FRotator::ZeroRotator);
		Turret->GiveOwnership(Player);                   // their input turns it
	}
};
```

When a player leaves, they let go of everything they held, on that tick: for an object they still own a held key or
button goes up, as if they had released it, and an input's fields are back at their defaults. A field marked
absolute (where they aim, the weapon they chose) keeps its last value, unless it is a button.
To take the object out of the match, see
[Removing it when they leave](spawning.md#removing-it-when-they-leave).

A {{view-method}} reads **this machine's** input, this frame's: it only shows.

:::unity godot-csharp
To skip objects nobody owns, mark the method `[Simulate, With<Owner>]`.
:::

:::unreal
Mark the method `SIMULATE(WithOwner)` so it runs for the Actors a player owns. One that reads input for Actors nobody owns
reads the host's.
:::

:::web
**An input is a class that extends `Input`.** Its `sample` reads this tick's devices into its fields on the player's
own machine, and only its fields are sent. A `@simulate` method that takes it as a parameter gets the owner's. An
input's fields are numbers, booleans, vectors and the like: text, lists, maps and sets are refused (`PTS0001`).

```ts web file=controls.ts
import { Input, Vec2, type Devices } from "@purrnet/cheetah";

export class Controls extends Input {
    move = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.d.pressed ? 1 : 0) - (k.a.pressed ? 1 : 0), (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0));
    }
}
```
:::

A menu button that changes the match sends a command instead: [Commands](commands.md).

## What a cheater can send

A player's machine sends its input, so a changed game can send any number. Every machine repairs what comes in before your
code reads it:

- **Never NaN or infinity**: each becomes 0.
- **Sticks, triggers and keys stay in range**: each axis from -1 to 1, a trigger from 0 to 1.
- **What has no range isn't cut**: how far the mouse moved, where it points, and the camera.

The range is each axis's own. W and D held together are `(1, 1)`, which is longer than 1, so limit the length where
diagonal movement shouldn't be faster. Check rules, like a cooldown or a price, in the match.

:::unity
**An Input System action is limited by its bindings.** One whose bindings are all sticks, triggers, keys and buttons gives -1
to 1 an axis. One with the mouse, a position, or a processor that makes it larger (`Scale` above 1) can give any number. The build
reads this from your `.inputactions` files, so rebind while playing to controls of the same kind: a stick's action rebound
to the mouse is cut at 1. Where the build can't tell which action you read, it hints at the line (PCS0943).
:::

:::unreal
**An Input Action is limited by its mappings.** One whose keys, in all your Mapping Contexts, are sticks, triggers, keys and
buttons gives -1 to 1 an axis. One with the mouse or touch, with a modifier that makes it larger (a Scalar above 1), or set to add its
keys up (Cumulative) can give any number, and so can one that only your code maps. The build reads this from your assets, so
rebind while playing to keys of the same kind: a stick's action rebound to the mouse is cut at 1.
:::

:::unity godot-csharp
**Your own input's fields have no range until you give one.** Write it on the field:

```csharp unity project=limits
using PurrNet.Cheetah;

public struct Steering : IInput
{
    [Clamp(-1, 1)] public Vector2 move;                      // each axis
    [Clamp(0, 5)] public int weapon;
}

public class Boat : SimulatedIdentity
{
    public float speed = 5f;

    [Simulate]
    void Steer(in Steering input)
    {
        Vector2 way = Vector2.ClampMagnitude(input.move, 1f); // no faster diagonally
        transform.localPosition += new Vector3(way.x, 0f, way.y) * speed * Match.deltaTime;
    }
}
```

```csharp godot-csharp project=limits file=Boat.cs
public struct Steering : IInput
{
    [Clamp(-1, 1)] public Vector2 Move;                      // each axis
    [Clamp(0, 5)] public int Weapon;
}

public partial class Boat : SimulatedIdentity
{
    [Export] public float Speed = 5f;

    [Simulate]
    void Steer(in Steering input)
    {
        Vector2 way = input.Move.LimitLength(1f);            // no faster diagonally
        Position += new Vector3(way.X, 0f, way.Y) * Speed * Match.DeltaTime;
    }
}
```
:::

:::godot web unreal
**Your own input's fields have no range.** Limit each where you read it.
:::

:::unity
## Keys, buttons and axes

Your simulated code reads input as a Unity script does: `Input.GetKey`, `Input.GetAxisRaw("Horizontal")`,
`Keyboard.current`, `Camera.main.ScreenPointToRay(Input.mousePosition)`. You write no input struct. When purr builds
the game it sends, for each player, what your code reads and nothing else.

| You write | The simulation reads |
|---|---|
| `Input.GetKey(KeyCode.W)`, `GetKeyDown`, `GetKeyUp` | that key held, going down this tick, going up this tick |
| `Input.GetMouseButton(0)` to `(4)` | the mouse's buttons |
| `Input.GetAxisRaw("Horizontal")`, `Input.GetButton("Jump")`, `GetButtonDown`, `GetButtonUp` | the name's bindings in your project's Input Manager (Project Settings > Input Manager): its keys, buttons, mouse and joystick axes, dead zone, sensitivity and invert |
| `Input.GetAxis("Mouse X")`, `"Mouse Y"`, `"Mouse ScrollWheel"` | what the mouse moved since the last tick, at the name's sensitivity |
| `Keyboard.current.spaceKey.isPressed`, `Mouse.current.leftButton`, `Gamepad.current.leftStick.ReadValue()` | the same, by the Input System's names |

`GetAxis` is read as `GetAxisRaw` (a hint says so, with the one line that eases it).

A name you added in Project Settings > Input Manager (`"Sprint"`, `"Strafe"`) is read by its bindings, and a
default whose keys you changed by the keys you gave it. Change a binding and the next build has it. A name your
Input Manager doesn't have is a build error that lists the names it has.

**Refused, with what to write instead:**

- **An axis read as a button** (`Input.GetButton("Horizontal")`, or any name with a negative button): read it
  with `Input.GetAxisRaw` and test the number (`> 0`).
- **An entry of joystick 2 or above**: each player has one pad, on their own machine. Set its Joy Num to "Get
  Motion from all Joysticks".
- **A button or an axis the simulation's devices don't have** (a key named `"hyper"`, a joystick's 8th axis): the
  error lists the ones there are.

With `using UnityEngine.InputSystem;` beside `using PurrNet.Cheetah;`, `Keyboard`, `Mouse`, `Gamepad`, `Pointer`
and `Touchscreen` are the Input System's, as in any Unity script: no alias needed.

## The Input System's actions

Your actions work in simulated code too: read them, or subscribe to them. Find them in `Awake`, as in any Unity script.

```csharp unity project=actions
using UnityEngine.InputSystem;

public class Hero : SimulatedIdentity
{
    public InputActionReference fire;                   // set in the Inspector
    InputAction move, jump;
    public Vector2 dir;
    public int jumps, shots;

    void Awake()
    {
        move = InputSystem.actions.FindAction("Move");
        jump = InputSystem.actions.FindAction("Jump");
    }

    [On<Events.Spawned>]
    void OnSpawned() => fire.action.performed += OnFire;

    void OnFire(InputAction.CallbackContext context) => shots++;

    [Simulate]
    void OnTick()
    {
        dir = Vector2.ClampMagnitude(move.ReadValue<Vector2>(), 1f); // no faster diagonally
        if (jump.WasPressedThisFrame()) jumps++;
    }
}
```

The class Unity generates from your actions works the same way (`controls.Player.Jump.IsPressed()`), and so does an
input manager of your own that holds it (`InputManager.Instance.Controls.Player.Jump`).

- **You can read** `IsPressed`, `WasPressedThisFrame`, `WasReleasedThisFrame`, `WasPerformedThisFrame`, `triggered`,
  `IsInProgress`, and `ReadValue` of a `float`, `int`, `Vector2` or `Vector3`. "This frame" is this tick, and a quick tap
  is never missed or counted twice. A mouse delta is everything it moved since the last tick.
- **You can subscribe to** `started`, `performed` and `canceled`, with a method of the class or a lambda. The handler runs
  in the tick, at most once a tick, so it can change simulated state.
- **Subscribe in simulated code** (`[On<Events.Spawned>]`). A subscription in `OnEnable` is plain Unity: use it for a
  sound or a menu, unsubscribe in `OnDisable`, and check `isOwner` in the handler on a player's object (each machine has a
  copy of every player's).
- **A simulated subscription ends with its object**, and its handlers don't run while the object or script is off. To stop
  sooner, use `-=` in simulated code with the same method. A lambda can't be taken off, as in any C#.
- **Bindings stay Unity's**: composites, Hold and Tap, rebinding while playing and turning a map off all work.
- **Each object hears its own owner's input.**

**Refused, with what to write instead:** `Enable()` in simulated code (write it in `Awake`), `context.time` and
`context.control`, another object's action, and PlayerInput's messages (`void OnMove(InputValue value)`).

## Typing in a chat box

The match reads the keyboard while a player types too, so a "w" in a chat message also walks. Let go of the keys while
the text field has the focus. Put this on an object in the match's scene, beside the chat box:

```csharp unity file=ChatFocus.cs project=chat
using PurrNet.Cheetah.Unity;
using UnityEngine.UI;

public class ChatFocus : MonoBehaviour
{
    public InputField field;                            // or a TMP_InputField
    PurrRunner runner;

    void Start()                                        // in OnEnable the runner may not be there yet
    {
        runner = PurrRunner.current;
        if (runner != null) runner.editInput += LetGo;
    }

    void OnDestroy()
    {
        if (runner != null) runner.editInput -= LetGo;
    }

    void LetGo(ref PurrEmbedInput input)
    {
        if (!field.isFocused) return;
        foreach (string key in PurrInputReader.Keys) input.Hold(key, false);
    }
}
```

This is for `Input`, `Keyboard.current` and `Devices`. The mouse and the gamepad still work. With the Input System's
actions, turn their map off in your UI's code as the field gets the focus
(`InputSystem.actions.FindActionMap("Player").Disable()`), and `Enable()` it as the field loses it.

## A pad without the Input System package

With the Input System package, the simulation reads the pad itself. Without it (Project Settings > Player > Active
Input Handling set to Input Manager), Unity gives a stick, a trigger or the d-pad only under a name of your Input
Manager, so the simulation reads them there by eight entries of its own, "Purr Joystick X Axis" and on. You do
nothing for them: the editor adds the ones your Input Manager lacks as it loads, as Play starts and before a player
build, and leaves your own entries as they are. They are saved in `ProjectSettings/InputManager.asset`, so commit
them with your project; a player build carries them. A game that reads `Input.GetAxisRaw("Horizontal")` moves with
the pad's left stick as with the keys.

If the file can't be written (read-only, not checked out in your version control), the Console says so once, and a
stick reads 0 until it can be.

## A key, a button's name or a tag set in the Inspector

```csharp unity project=door
public class Door : SimulatedIdentity
{
    public KeyCode useKey = KeyCode.E;     // each door's own, set in the Inspector
    public string letIn = "Player";        // the tag it lets in
    public Door visitor;
    public int opened, passing;

    [Simulate]
    void OnTick()
    {
        if (Input.GetKeyDown(useKey)) opened++;
        if (visitor.CompareTag(letIn)) passing++;
        if (opened == 2) useKey = KeyCode.F;
    }
}
```

A `KeyCode` field read as a key can be the keys it is given **by name**:
- the one it is declared with;
- those your code gives it (`useKey = KeyCode.F;`, or `new Door { useKey = KeyCode.G }` where you make one);
- those the Inspector gives your prefabs' and scenes' objects.

purr's build finds them all, and each player's input sends those keys and no others. A prefab you add later is found
by the next build. A `string` field you read as a tag (`CompareTag(letIn)`, `other.tag == letIn`, `tag = alarm`) is
the same, for the tags your code names: the match keeps which of them it holds, a number, not its text. You can
search by it too:

```csharp unity fragment
public string enemyTag = "Enemy";                   // "Boss" on the turrets that aim at bosses

[Simulate]
void OnTick()
{
    foreach (GameObject enemy in GameObject.FindGameObjectsWithTag(enemyTag)) { ... }
    GameObject first = GameObject.FindWithTag(enemyTag);
}
```

A search goes through each tag your code names and takes the one the field holds, so a turret set to `"Boss"` in the
Inspector finds what your code calls a boss. The objects come in the simulation's order, the same on every machine,
not Unity's. Plain C# (a HUD) reading `enemyTag` reads the object's own value, what the Inspector gave it, not what
the match changed it to; the Console says so where it reads it. So is a `string` field you read as one of the Input
Manager's names (`public string fireButton = "Fire1";` read as `Input.GetButtonDown(fireButton)`), for the names your
Input Manager has.

**Refused, with what to write instead:**

- **A key chosen while the game runs** (`useKey = key;` in a `[Command]`, a local, `useKey++`): it could be any
  key, which would send the whole keyboard every tick. A key the player rebinds is their machine's: keep it in a
  MonoBehaviour, read it there and call a `[Command]`.
- **A key the simulation's devices don't have** (`KeyCode.F13`), in your code or in the Inspector. The error lists
  the keys there are: the keyboard by place, the mouse's five buttons, the gamepad's.
- **A name chosen while the game runs** given to a field read as a button's name (`fireButton = picked;`): give it
  a name by name. A field set in the Inspector to a name your Input Manager doesn't have is a build error.
- **A tag field set in the Inspector to a tag your code names nowhere.** Name it where you ask for it
  (`CompareTag("Respawn")`), or give the field that tag in code.
- **A tag chosen while the game runs** given to a tag field (`enemyTag = picked.ToString();`): pick by the text among
  the tags your code names, `enemyTag = picked.ToString() == "Boss" ? "Boss" : "Enemy";`. The error writes that line.
- **A search by a local or a parameter** (`GameObject.FindWithTag(name)`): search by each tag's name, or keep the tag in
  a field.

## The camera and the screen

```csharp unity project=aim
public class Turret : SimulatedIdentity
{
    public Vector3 target;
    public Quaternion facing;

    [Simulate]
    void OnTick()
    {
        Ray ray = Camera.main.ScreenPointToRay(Input.mousePosition);
        facing = Quaternion.LookRotation(ray.direction);
        if (Physics.Raycast(ray, out RaycastHit hit)) target = hit.point;
    }
}
```

**In simulated code, `Camera.main` reads Unity's main camera on the object owner's machine.**
Unity selects it by the **MainCamera** tag. Giving a player ownership doesn't switch cameras.
What your code asks of it there (a ray through the pointer, a place in the world under it, a fraction of the screen)
is worked out by Unity on that player's machine every frame, and sent as that player's input. Every other machine
uses what the owner's machine sent, so the turret turns the same way everywhere. The query after it is the
simulation's own, on the simulation's bodies.

This works for an expression made of `Camera.main`, the pointer (`Input.mousePosition`,
`Mouse.current.position`, `Pointer.current.position`), the screen's size (`Screen.width`, `Screen.height`), what a
camera works out (`ScreenPointToRay`, `ScreenToWorldPoint`, `ScreenToViewportPoint`, `WorldToScreenPoint`, and the
viewport's), numbers and Unity's vector math. Keep the answer in a local and use it as you like. You add nothing to
your scene for it, and it works the same in a player build. The same expression written twice is sent once.

### A camera the player turns

Turn the camera in a plain script, every frame. It isn't part of the match, so it never waits for a tick and a
correction never moves its aim. Simulated code reads where it looks from `Camera.main.transform`:

```csharp unity support file=PlayerCamera.cs project=look
public class PlayerCamera : MonoBehaviour              // plain Unity, on the camera tagged MainCamera
{
    public float sensitivity = 2f;
    float yaw, pitch;

    void LateUpdate()
    {
        yaw += Input.GetAxisRaw("Mouse X") * sensitivity;
        pitch = Mathf.Clamp(pitch - Input.GetAxisRaw("Mouse Y") * sensitivity, -89f, 89f);
        transform.rotation = Quaternion.Euler(pitch, yaw, 0f);
    }
}
```

```csharp unity project=look
public class Walker : SimulatedIdentity
{
    public float speed = 5f;
    public Vector3 aim;

    [Simulate]
    void OnTick()                                       // the owner's camera, sent as their input
    {
        Quaternion facing = Quaternion.Euler(0f, Camera.main.transform.eulerAngles.y, 0f);
        Vector3 move = new Vector3(Input.GetAxisRaw("Horizontal"), 0f, Input.GetAxisRaw("Vertical"));
        transform.localPosition += facing * move.normalized * speed * Match.deltaTime;
        transform.localRotation = facing;
        aim = Camera.main.transform.forward;
    }
}
```

You can read `position`, `rotation`, `eulerAngles`, `forward`, `right`, `up`, the `local` forms and the scales, and call
`TransformDirection` and `InverseTransformDirection`. `Transform cam = Camera.main.transform;` works too, in a local or
in a field set in `Start`.

**Only what your code reads is sent.** How the camera is turned goes as angles, once, however many ways you read it:
`eulerAngles.y` is one number, `forward` two, and any mix with `rotation`, `right` or `up` three. The vectors are worked
out from those on every machine. `position` is three numbers more, so leave it out when you only need the direction.

Keep the player's camera active, enabled and tagged **MainCamera**. While `Camera.main` is unavailable,
positions are zero and directions point along Z. If sampling finds no camera in two consecutive frames,
Cheetah warns once per Play session.

When a guest joins, the match can run ticks before the first camera sample arrives. Zero angles give
a forward direction of +Z. If a lobby camera is still tagged **MainCamera**, the first samples can then
point where that camera looks. Even a confirmed tick with fire held can contain the lobby camera's aim.

If a glider shoots straight ahead and its camera simply follows it, use `Vector3 forward = transform.forward;`
in the glider's simulation after applying that tick's turn. The shot follows the glider from its first tick,
including after respawn. Keep the camera switch in the local view.

If the player can aim independently, keep using camera input. Enable firing only once the intended camera
is active and selected as `Camera.main` on the owner's machine. Neither a fixed tick delay nor a test
against +Z tells you which camera supplied a sample.

**Refused, with what to write instead:**

- **A pixel place kept in a field** (`at = Input.mousePosition;`): another player's screen is another size. Keep
  what it means: a place in the world, a ray, or a fraction of the screen (`Input.mousePosition.x / Screen.width`).
  A pixel place read in a tick and kept in a local is fine.
- **A camera held in a field** (`public Camera eye;`) that is any camera but `Camera.main`: ask `Camera.main`. A
  field your code gives nothing but `Camera.main` (`cam = Camera.main;` in `Start`, or `if (cam == null) cam =
  Camera.main;`) is that camera, and compiles; one the Inspector shows needs `cam = Camera.main;` in an
  `[On<Events.EarlySpawned>]` or `[On<Events.Spawned>]` method, as a statement of its own, which replaces the
  Inspector's camera. A camera of each object's own belongs to plain C# (a MonoBehaviour), which can call a
  `[Command]` with what it found.
- **In a `[Command]`**: it runs for what a player sent. Ask the camera where you call the command, and send the
  answer as its parameter.
- **In a coroutine, or a method run later by `Invoke`**: input is a tick's. Keep what it needs in a field a
  `[Simulate]` method sets.
- **Changing the camera** (`Camera.main.transform.position = ...;`): it is Unity's object. Do it in a plain script, a
  `[View]` method or `View(() => ...)`.
- **The rest of its Transform** (`parent`, `TransformPoint` of a simulated value): the error gives the line to write.

## Touch

```csharp unity project=touch
public class Swiper : SimulatedIdentity
{
    public Vector2 dragged;
    public int taps;
    public Vector3 aim;

    [Simulate]
    void OnTick()
    {
        if (Input.touchCount > 0)
        {
            Touch touch = Input.GetTouch(0);
            if (touch.phase == TouchPhase.Moved) dragged += touch.deltaPosition;
        }
        foreach (Touch each in Input.touches)
            if (each.phase == TouchPhase.Began) taps++;
        Ray ray = Camera.main.ScreenPointToRay(Input.GetTouch(0).position);
        aim = ray.direction;
    }
}
```

| You write | The simulation reads |
|---|---|
| `Input.touchCount`, `Input.touches.Length` | the fingers on the owner's screen this tick, one lifting among them |
| `Input.GetTouch(n)`, `Input.touches[n]`, `foreach (Touch t in Input.touches)` | the nth finger, the first to touch first |
| a touch's `phase`, `deltaPosition`, `fingerId` | Began, Moved, Stationary or Ended this tick; what it moved since the last tick, in pixels; its slot, 0 to 9, the same while it touches |
| `Input.touchSupported` | whether the owner's machine has a touch screen |
| `Touchscreen.current.primaryTouch.press.wasPressedThisFrame`, `.delta.ReadValue()`, `.touchId`, `.phase`, `touches[i]` | the same, by the Input System's names |

**A finger's place** is on the owner's screen, like the mouse's: asked of `Camera.main` (a ray, a place in the
world) it is worked out on the owner's machine and sent, for a finger by a number you write
(`Input.GetTouch(0)`, or a local given it) or the primary touch. A `[View]` method reads it as it is.

**Refused, with what to write instead:**

- **A finger's `tapCount`, `pressure`, `radius`, `type`, `deltaTime`**: not sent. Count taps in a field of your
  own (`if (touch.phase == TouchPhase.Began) taps++;`).
- **A finger's place by a number worked out** (`Input.GetTouch(i).position` in a loop) or a slot's
  (`Touchscreen.current.touches[i].position`): ask it of a finger by a number you write, or of the primary touch.
- **A finger as a value** (handed to a method, kept in a field): read what you need of it where you use it, or
  name it with a local (`Touch touch = Input.GetTouch(0);`).
:::

:::unreal
## Input Actions and keys

Your simulated code reads **the same Input Actions as any Unreal character's**: mappings, modifiers, triggers and rebinding
are Enhanced Input's own. Choose the assets in Details, and add the Mapping Context in your Player Controller or Pawn as
always. Each player sends what the actions your code reads come to, and nothing else.

```cpp unreal file=Walker.h project=actions
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Walker.generated.h"

class UInputAction;

UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> MoveAction;   // an Axis2D (Vector2D) action
	UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(EditAnywhere) float Speed = 500;
	UPROPERTY() int32 Jumps = 0;

	SIMULATE(WithOwner) void Walk()
	{
		const FVector2D In = Input::Axis2D(MoveAction);
		AddActorWorldOffset(FVector(In.Y, In.X, 0) * Speed * Match::DeltaTime());
		if (Input::Started(JumpAction)) Jumps++;
		if (Input::IsKeyDown(EKeys::LeftShift)) AddActorWorldOffset(FVector(In.Y, In.X, 0) * Speed * Match::DeltaTime());
	}
};
```

| You write | The simulation reads |
|---|---|
| `Input::Axis(Action)`, `Axis2D`, `Axis3D` | the action's value |
| `Input::Triggered(Action)` | each tick it is triggered |
| `Input::Started(Action)`, `Completed(Action)` | the first of those ticks, and the one after the last |
| `Input::IsKeyDown(EKeys::W)`, `WasKeyJustPressed`, `WasKeyJustReleased` | a key, a mouse button (`EKeys::LeftMouseButton`) or a gamepad's (`EKeys::Gamepad_FaceButton_Bottom`), with no asset |
| `Input::Axis(EKeys::Gamepad_LeftTriggerAxis)`, `Axis2D(EKeys::Gamepad_Left2D)` | the gamepad's triggers and sticks |
| `Input::Axis2D(EKeys::Mouse2D)`, `Axis(EKeys::MouseWheelAxis)` | what the mouse moved since the last tick |

In a Blueprint they are the nodes **Match Action Axis 2D**, **Match Action Started**, **Match Is Key Down** and the rest,
under **Cheetah > Input**.

- An action left empty in Details is a warning in the Output Log, and reads as never pressed.
- An action mapped to the mouse or its wheel has everything they moved since the last tick, as `EKeys::Mouse2D` has.
- The actions need Enhanced Input's player input class, which new projects have: **Project Settings > Engine > Input > Default
  Player Input Class**. The Output Log says so where it's another.

**Refused, with what to write instead:**

- **An action that isn't this Actor's own property** (another Actor's, a local): give the class a `UPROPERTY` for it.
- **Input in a `COMMAND`**: it runs for what a player sent. Read it where you send the command, and send the answer.
- **Input in a method that waits** (`FMatchTask`): it is one tick's. Keep what it needs in a property a `SIMULATE` method sets.

## The camera and the pointer

Simulated code asks where the owner looks and points with the names a Player Controller has. Their machine works
it out, and it is sent as their input, so every machine has the same answer:

```cpp unreal file=Archer.h project=aim
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Archer.generated.h"

UCLASS()
class AArcher : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FVector Target = FVector::ZeroVector;
	UPROPERTY() FVector Aim = FVector::ForwardVector;

	SIMULATE(WithOwner) void Look()
	{
		const FRotator Control = Input::GetControlRotation();        // the way the player aims
		SetActorRotation(FRotator(0, Control.Yaw, 0));
		Aim = Control.Vector();
		FHitResult Hit;
		if (Input::GetHitResultUnderCursor(ECC_Visibility, false, Hit)) Target = Hit.ImpactPoint;
	}
};
```

| Of the player whose Actor it is | |
|---|---|
| `GetControlRotation()` | how the Player Controller is turned |
| `GetPlayerViewPoint(Location, Rotation)` | where the camera is, and how it is turned |
| `GetHitResultUnderCursor(Channel, false, Hit)`, `GetHitResultAtScreenPosition(At, Channel, false, Hit)` | the first of the match's collision there |
| `DeprojectMousePositionToWorld(From, Way)`, `DeprojectScreenPositionToWorld(X, Y, From, Way)` | the ray through a pixel. `false` while the pointer isn't over the game |
| `ProjectWorldLocationToScreen(Place, At)` | the pixel a place is seen at. `false` behind the camera |
| `GetMousePosition(X, Y)`, `GetViewportSize(X, Y)` | in pixels |

Turn the camera in plain code, every frame, as any Player Controller or Spring Arm does. It isn't part of the match, so it
never waits for a tick and a correction never moves a player's aim. `FPlayerCamera::Of(Player)` is any player's camera, in any
simulated code: [Who sees what](visibility.md).

When a guest joins, the match can run ticks before their first camera sample arrives: the camera is at the origin, looking
along +X. For a shot that has to be right in those ticks, use the Actor's own `GetActorForwardVector()`.

## Touch

A finger is a key, `EKeys::TouchKeys[ETouchIndex::Touch1]` to `Touch10`, and has a place on the screen:

```cpp unreal file=Swiper.h project=touch
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Swiper.generated.h"

UCLASS()
class ASwiper : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Taps = 0;
	UPROPERTY() FVector2D Dragged = FVector2D::ZeroVector;
	UPROPERTY() FVector2D Last = FVector2D::ZeroVector;
	UPROPERTY() FVector Target = FVector::ZeroVector;

	SIMULATE(WithOwner) void Feel()
	{
		float X = 0, Y = 0;
		bool bPressed = false;
		Input::GetInputTouchState(ETouchIndex::Touch1, X, Y, bPressed);
		const FVector2D At(X, Y);
		if (Input::WasKeyJustPressed(EKeys::TouchKeys[ETouchIndex::Touch1])) Taps++;
		else if (bPressed) Dragged += At - Last;
		Last = At;
		FHitResult Hit;
		if (Input::GetHitResultUnderFinger(ETouchIndex::Touch1, ECC_Visibility, false, Hit)) Target = Hit.ImpactPoint;
	}
};
```

Write which finger in the code, not in a variable: the player's input sends the ones your code names. **Use Mouse for Touch** in
Project Settings > Engine > Input tries it with the mouse, as in the rest of Unreal.
:::

:::godot godot-csharp
## Actions, keys and buttons

Make your actions in **Project Settings > Input Map** and read them in a tick, as usual.
:::

:::godot
```gdscript godot file=shooter.gd
class_name Shooter
extends SimulatedIdentity

var shots := 0
var heading := 0.0
var sprinting := false


#@simulate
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

Godot answers for the actions on each player's own machine, whatever they're bound to there, and the match gets the
answers. So a settings menu that rebinds with `InputMap.action_erase_events` and `InputMap.action_add_event`, and an
on-screen button that calls `Input.action_press`, work while the match runs, for that player alone.

An action is named with a string written there, `Input.is_action_pressed("jump")`, and one the Input Map doesn't have
is refused (`PGD0027`), with where to add it, unless a script of yours adds actions (`InputMap.add_action`). A key or a
mouse button is Godot's constant written there (`PGD0024`). Another `Input` method is refused (`PGD0025`): read an
action, an axis, a vector or a key instead.
:::

:::godot-csharp
```csharp godot-csharp file=Shooter.cs
public partial class Shooter : SimulatedIdentity
{
    public int Shots;
    public float Heading;
    public bool Sprinting, Aiming;

    [Simulate]
    void Aim()
    {
        float turn = Input.GetAxis("move_left", "move_right");
        Heading -= turn * 0.05f;
        if (Input.IsActionJustPressed("fire")) Shots++;
        Sprinting = Input.IsKeyPressed(Key.Shift);
        Aiming = Input.IsMouseButtonPressed(MouseButton.Right);
    }
}
```

| You write | The match reads |
|---|---|
| `Input.IsActionPressed("fire")`, `IsActionJustPressed`, `IsActionJustReleased` | the action held, going down this tick, going up this tick |
| `Input.GetActionStrength("fire")`, `GetActionRawStrength` | how far the action is pressed, `0` to `1`, past its deadzone (raw: without it) |
| `Input.GetAxis("left", "right")`, `Input.GetVector("left", "right", "up", "down")` | as Godot's: two actions' strengths as a number; four as a vector with one round deadzone, the one given or the four actions' average |
| `Input.IsKeyPressed(Key.W)`, `Input.IsPhysicalKeyPressed(Key.W)` | that key held; `Key.Shift`, `Key.Ctrl` and `Key.Alt` are either side's |
| `Input.IsMouseButtonPressed(MouseButton.Left)` | that mouse button held: `Left`, `Right`, `Middle`, `Xbutton1` or `Xbutton2` |

Godot answers for the actions on each player's own machine, whatever they're bound to there, and the match gets the
answers. So a settings menu that rebinds with `InputMap.ActionEraseEvents` and `InputMap.ActionAddEvent`, and an
on-screen button that calls `Input.ActionPress`, work while the match runs, for that player alone.

An action the Input Map doesn't have is refused (`PGC0006`), unless a script of yours adds actions
(`InputMap.AddAction`). An action's name, a key, a mouse button and the deadzone of `GetVector` are constants written
there (`PCS0522`). Another `Godot.Input` method is refused, with the ones there are.
:::

:::godot godot-csharp
## The camera and the pointer

```gdscript godot file=aimer.gd
class_name Aimer
extends SimulatedIdentity

var target := Vector3.ZERO


#@simulate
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

```csharp godot-csharp file=Aimer.cs
public partial class Aimer : SimulatedIdentity
{
    public Vector3 AimFrom, AimAlong;
    public Vector2 Share;

    [Simulate]
    void Aim()
    {
        var camera = GetViewport().GetCamera3D();
        var mouse = GetViewport().GetMousePosition();
        AimFrom = camera.ProjectRayOrigin(mouse);
        AimAlong = camera.ProjectRayNormal(mouse);
        Share = mouse / GetViewport().GetVisibleRect().Size;
    }
}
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
:::

:::godot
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
:::

:::godot-csharp
| What you ask | Written |
|---|---|
| The camera and the pointer | `GetViewport().GetCamera3D()`, `GetViewport().GetMousePosition()` |
| The screen's size | `GetViewport().GetVisibleRect().Size`, `GetViewportRect().Size` |
| What a camera works out | `ProjectRayOrigin`, `ProjectRayNormal`, `ProjectPosition`, `UnprojectPosition`, `IsPositionBehind`, a 2D camera's `GetScreenCenterPosition` |
| The camera's numbers | `Fov`, `Zoom`, and `Mathf` over them |
| The pointer in the 2D world | `GetGlobalMousePosition()`, through the owner's `Camera2D` |

**Refused, with what to write instead:**

- **A pixel place kept in a field** (`At = GetViewport().GetMousePosition();`): another player's screen is another
  size. Keep a place in the world (`camera.ProjectPosition(mouse, 10f)`), a ray, or a fraction of the screen. A pixel
  place kept in a local is fine.
- **In a `[Command]`**: ask the camera where you call the command, and send the answer as its parameter.
- **The camera node's other members** (`camera.GlobalPosition`): the camera is the player's machine's. Use what it works
  out, or read it in a `[View]`.

In a test without a window, keys are pressed with `Input.ParseInputEvent`: see [Testing](testing.md).
:::

:::unity godot-csharp web
## Your own input

Input of your own (where the mouse points, a stick and a button read together) is a type the player's machine fills
from its `Devices` once a tick. The match sends it and hands it to a tick method of the objects that player owns.
Each button has `pressed` (held at any time since the last tick), `down` (going down this tick) and `up` (going up
this tick).
:::

:::unity godot-csharp
```csharp unity file=Kicker.cs
public struct Aim : IInput
{
    public Vector2 at;
    public bool kick;

    void Sample(in Devices devices)
    {
        at = devices.mouse.position;
        kick = devices.keyboard.space.down || devices.mouse.left.down;
    }
}

public class Kicker : SimulatedIdentity
{
    public int kicks;
    public Vector2 aimedAt;

    [Simulate]
    void Kick(in Aim aim)                                   // the owner's Aim, that tick
    {
        aimedAt = aim.at;
        if (aim.kick) kicks++;
    }
}
```

```csharp godot-csharp file=Kicker.cs
public struct Aim : IInput
{
    public Vector2 At;
    public bool Kick;

    public void Sample(Devices devices)
    {
        At = devices.mouse.position;
        Kick = devices.keyboard.space.down || devices.mouse.left.down;
    }
}

public partial class Kicker : SimulatedIdentity
{
    public int Kicks;
    public Vector2 AimedAt;

    [Simulate]
    void Kick(in Aim aim)                                   // the owner's Aim, that tick
    {
        AimedAt = aim.At;
        if (aim.Kick) Kicks++;
    }
}
```
:::

:::unity
`Devices` has the `keyboard` (each key by its place: `w`, `space`, `leftShift`, `upArrow`, `digit1`...), the `mouse`
(`left`, `right`, `middle`, `position`, `delta`, `scroll`), the first `gamepad`, the `touchscreen` and the `pointer`.
When a guest predicts another player's input, a field marked `[Absolute]` (a point in the world) keeps its last value,
one marked `[DontExtrapolate]` goes back to its default at once, one marked `[Accumulate]` has zero, and the others go
back to their defaults after 0.15 seconds, so a held button doesn't stay held.
:::

:::godot-csharp
`Devices` has the `keyboard` (each key by its place: `w`, `space`, `upArrow`, `digit1`...) and the `mouse` (`left`,
`right`, `middle`, `position`, `delta`). `Sample` may read the Input Map too, as a tick method does
(`Input.GetVector("left", "right", "up", "down")`); one that reads only Godot's `Input` takes no parameter,
`public void Sample()`.
:::

:::web
```ts web file=aim.ts project=aim-web
import { Input, Vec2, type Devices } from "@purrnet/cheetah";

export class Aim extends Input {
    at = Vec2.zero;
    kick = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        let x = devices.gamepad.leftStick.x;
        let y = devices.gamepad.leftStick.y;
        if (k.a.pressed) x = -1;
        if (k.d.pressed) x = 1;
        if (k.w.pressed) y = 1;
        if (k.s.pressed) y = -1;
        this.at = new Vec2(x, y);
        this.kick = k.space.down || devices.mouse.left.down;
    }
}
```

| You read | What it is |
|---|---|
| `devices.keyboard.w`, `space`, `leftShift`, `upArrow`, `digit1`, `f1`, `numpad0` and the rest | a key, by its place on the keyboard |
| `devices.mouse.left`, `right`, `middle`, `back`, `forward`; `position`, `delta`, `scroll` | the mouse's buttons; its place on the game's element in pixels from the bottom left, what it moved, the wheel |
| `devices.gamepad.leftStick`, `rightStick`, `leftTrigger`, `rightTrigger`, `buttonSouth` and the rest, `dpad.up`, `connected` | the first pad, by the standard mapping |
| `devices.pointer.position`, `delta`, `press`, `touch` | the mouse or the first finger, and whether it is a touch |

With the `canvas` option of `Simulation.load`, the mouse, touches and the screen's size are measured on that element,
and keys typed into the page's fields (`input`, `textarea`, `select`) stay with the page.

In `sample`, two taps of Space or two left clicks on consecutive ticks each give a `down`, even when `pressed`
stays true across both ticks. Holding the button gives one `down`, including when the keyboard auto-repeats.
Several presses before the same sample share one boolean. Use a [command](commands.md) per action if each must count.
:::

:::unity
## Hold to charge, release to launch

Use `[Absolute]` when you compare a held button with a value saved in the simulation and only a real release
should launch. Other machines will keep charging until they hear that the player let go.

```csharp unity file=Launcher.cs project=charge
public struct ChargeInput : IInput
{
    [Absolute] public bool hold;

    void Sample(in Devices devices)
    {
        hold = devices.keyboard.space.pressed;
    }
}

public class Launcher : SimulatedIdentity
{
    public int chargeTicks, launches;

    [Simulate]
    void Charge(in ChargeInput input)
    {
        if (input.hold) chargeTicks++;
        else if (chargeTicks > 0)
        {
            launches++;
            chargeTicks = 0;
        }
    }
}
```

With `[DontExtrapolate]`, the first guess after a held sample is `false`. That looks like a release to this code.
Each new held sample can undo the launch and move it to the next guessed tick. In one two-player test,
the guest heard 350 predicted launches for two confirmed shots. An ordinary field can do the same after
0.15 seconds. For a one-tick action such as a jump request, use [`[Accumulate]`](#adding-up-between-ticks).

For a sound that should play only on confirmation, use a [verified event handler](events.md)
(`[On<Launched>, Local, Verified]`). A predicted sound can still be heard after rollback undoes the shot.
:::

:::unity godot-csharp
## Guess less of another player's input

A guest guesses that another player still holds what they last held, so one who lets go is shown going a little too far.
`Extrapolate` changes the guess. It runs on other players' input before each guessed tick, and never on real input. This
one fades their movement out:

```csharp unity project=fade
public struct WalkInput : IInput
{
    public Vector2 move;

    void Sample(in Devices devices)
    {
        move = devices.gamepad.leftStick;
    }

    void Extrapolate()
    {
        move *= 0.7f;                                       // lower: they overshoot less, and are shown further behind
    }
}
```

```csharp godot-csharp file=WalkInput.cs project=fade
public struct WalkInput : IInput
{
    public Vector2 Move;

    public void Sample()
    {
        Move = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
    }

    public void Extrapolate()
    {
        Move *= 0.7f;                                       // lower: they overshoot less, and are shown further behind
    }
}
```

`Extrapolate` works from the input's own fields alone. To not guess others at all, see
[Other players overshoot when they stop](settings.md#other-players-overshoot-when-they-stop).
:::

## Input from your own script

When a value is worked out by your own code (mouse look with your own smoothing, an on-screen joystick, an aim
assist), that code sets the input itself:

:::unity godot-csharp
```csharp unity file=PlayerControls.cs project=setinput
using PurrNet.Cheetah.Unity;                            // PurrRunner

public struct PlayerInput : IInput
{
    [Absolute] public float yaw;                        // where they face: a guess keeps it
    public Vector2 move;
    [DontExtrapolate] public bool jump;                 // a guess lets go of it at once
}

public class PlayerControls : MonoBehaviour             // plain Unity, every frame
{
    float yaw;

    void Update()
    {
        yaw += Input.GetAxisRaw("Mouse X");
        PurrRunner.current.SetInput(new PlayerInput
        {
            yaw = yaw,
            move = new Vector2(Input.GetAxisRaw("Horizontal"), Input.GetAxisRaw("Vertical")),
            jump = Input.GetKey(KeyCode.Space),
        });
    }
}
```

```csharp godot-csharp file=PlayerControls.cs project=setinput
public struct PlayerInput : IInput
{
    [Absolute] public float Yaw;                        // where they face: a guess keeps it
    public Vector2 Move;
    [DontExtrapolate] public bool Jump;                 // a guess lets go of it at once
}

public partial class PlayerControls : Node              // plain Godot, every frame
{
    float yaw;

    public override void _UnhandledInput(InputEvent @event)
    {
        if (@event is InputEventMouseMotion moved) yaw -= moved.Relative.X * 0.005f;
    }

    public override void _Process(double delta)
    {
        Session.SetInput(new PlayerInput
        {
            Yaw = yaw,
            Move = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down"),
            Jump = Input.IsActionPressed("ui_accept"),
        });
    }
}
```

:::

:::unreal
Say what the input holds in a struct of its own:

```cpp unreal file=Pilot.h project=setinput
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Pilot.generated.h"

USTRUCT(BlueprintType)
struct FPilotInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, meta = (Absolute)) float Yaw = 0;            // where they face: a guess keeps it
	UPROPERTY(BlueprintReadWrite) FVector2D Move = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, meta = (DontExtrapolate)) bool bJump = false;    // a guess lets go of it at once
};

UCLASS()
class APilot : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Speed = 500;
	UPROPERTY() int32 Jumps = 0;
	FVector2D Stick = FVector2D::ZeroVector;                                   // no UPROPERTY: this machine's own

	virtual void Tick(float DeltaSeconds) override;                            // plain Unreal, every frame

	SIMULATE(WithOwner) void Fly(const FPilotInput& In);                       // the owner's, on every machine
};
```

`Tick` fills it and hands it over each frame, and `Fly` runs with it once a tick:

```cpp unreal file=Pilot.cpp project=setinput
#include "Pilot.h"

#include "GameFramework/PlayerController.h"

void APilot::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!IsOwner() || !Player) return;
	const FVector2D Wants(Player->IsInputKeyDown(EKeys::W) - Player->IsInputKeyDown(EKeys::S), Player->IsInputKeyDown(EKeys::D) - Player->IsInputKeyDown(EKeys::A));
	Stick = FMath::Vector2DInterpTo(Stick, Wants, DeltaSeconds, 8);
	FPilotInput In;
	In.Yaw = Player->GetControlRotation().Yaw;
	In.Move = Stick;
	In.bJump = Player->IsInputKeyDown(EKeys::SpaceBar);
	Session::SetInput(In);
}

void APilot::Fly(const FPilotInput& In)
{
	const FRotator Facing(0, In.Yaw, 0);
	AddActorWorldOffset(Facing.RotateVector(FVector(In.Move.X, In.Move.Y, 0)) * Speed * Match::DeltaTime());
	SetActorRotation(Facing);
	if (In.bJump) Jumps++;
}
```
:::

:::godot
Say what the input holds in a script of its own:

```gdscript godot file=aim.gd project=setinput
class_name Aim
extends SimulatedInput

#@absolute   # where they face: a guess keeps it
var yaw := 0.0
var move := Vector2.ZERO
#@dont_extrapolate   # a guess lets go of it at once
var jump := false
```

A plain script fills one and hands it over each frame:

```gdscript godot file=controls.gd project=setinput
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
:::

:::unity godot godot-csharp
Simulated code takes it as a parameter:
:::

:::godot
```gdscript godot file=walker.gd project=setinput
class_name Walker
extends SimulatedIdentity

@export var speed := 5.0
var jumps := 0


#@simulate
func _step(delta: float, aim: Aim) -> void:             # the owner's, on every machine
	var facing := Quaternion(Vector3.UP, aim.yaw)
	position += facing * Vector3(aim.move.x, 0.0, aim.move.y) * speed * delta
	quaternion = facing
	if aim.jump:
		jumps += 1
```

A handler of the node's own signals takes it the same way, after the signal's own parameters, and either can hand it on
to a helper. The input's own functions can be called too, if all they read is its fields.
:::

:::unity godot-csharp
```csharp unity project=setinput
public class Walker : SimulatedIdentity
{
    public float speed = 5f;
    public int jumps;

    [Simulate]
    void OnTick(in PlayerInput input)                   // the owner's, on every machine
    {
        Quaternion facing = Quaternion.Euler(0f, input.yaw, 0f);
        transform.localPosition += facing * new Vector3(input.move.x, 0f, input.move.y) * speed * Match.deltaTime;
        transform.localRotation = facing;
        if (input.jump) jumps++;
    }
}
```

```csharp godot-csharp file=Walker.cs project=setinput
public partial class Walker : SimulatedIdentity
{
    public float Speed = 5f;
    public int Jumps;

    [Simulate]
    void OnTick(in PlayerInput input)                   // the owner's, on every machine
    {
        Quaternion facing = new Quaternion(Vector3.Up, input.Yaw);
        Position += facing * new Vector3(input.Move.X, 0f, input.Move.Y) * Speed * Match.DeltaTime;
        Quaternion = facing;
        if (input.Jump) Jumps++;
    }
}
```
:::

:::web
```ts web file=walker.ts project=setinput
import { absolute, dontExtrapolate, Events, type i32, Input, Match, on, Quat, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class PlayerInput extends Input {
    @absolute yaw = 0;                                  // where they face: a guess keeps it
    move = Vec2.zero;
    @dontExtrapolate jump = false;                      // a guess lets go of it at once
}

export class Walker extends Simulated {
    speed = 5;
    jumps: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Walker.findAll())
            if (theirs.owner === e.player) return;      // they came back, and still have it
        Walker.spawn({ owner: e.player });
    }

    @simulate walk(input: PlayerInput) {                // the owner's, on every machine
        const facing = Quat.euler(0, input.yaw, 0);
        const moved = facing.rotate(new Vec3(input.move.x, 0, input.move.y)).scale(this.speed * Match.deltaTime);
        this.position = this.position.add(moved);
        this.rotation = facing;
        if (input.jump) this.jumps++;
    }
}
```

The page fills one and hands it over each frame:

```ts web file=main.ts project=setinput
import { Simulation, Vec2 } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { PlayerInput } from "./walker.js";

const sim = await Simulation.load(game, { start: true });
const input = new PlayerInput();
let stick = Vec2.zero;                                  // your on-screen joystick's
addEventListener("mousemove", e => { input.yaw -= e.movementX * 0.005; });
addEventListener("keydown", e => {
    if (e.code !== "Space" || e.repeat) return;
    input.jump = true;
    sim.setInput(input);                               // remember the press even if frames stop
    input.jump = false;                                // the next frame sends the release
});

function frame() {
    input.move = stick;
    sim.setInput(input);
    sim.frame();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
```
:::

:::web
Each tick, `sample(devices)` starts with the values the page last submitted through `sim.setInput(input)`.
Changes made inside `sample` apply to that tick only. To keep a lane selection between key presses,
store the lane on the page and submit it with `sim.setInput` when it changes.
:::

A headset, a hand or anything else that's tracked goes in a `TrackedTransform`: [VR](vr.md).

### Adding up between ticks

Frames and ticks don't line up: a tick can cover several frames, and a frame several ticks. That matters for what
**happened** in a frame: how far the mouse moved, how many steps the wheel turned, a tap. Mark such a field
{{accumulate}}. Each time you set the input it's added to what waits, the next tick takes the whole sum, and the tick
after that has zero (`false` for a bool). So give it what is new in this frame, and never keep a total or reset one.

:::unity godot-csharp
```csharp unity file=TurretControls.cs project=accumulate
using PurrNet.Cheetah.Unity;

public struct TurretInput : IInput
{
    [Accumulate] public float turn;                     // how far, since the last tick
    [Accumulate] public bool fire;                      // true in one tick
}

public class TurretControls : MonoBehaviour             // plain Unity, every frame
{
    void Update()
    {
        PurrRunner.current.SetInput(new TurretInput
        {
            turn = Input.GetAxisRaw("Mouse X"),         // this frame's
            fire = Input.GetMouseButtonDown(0),
        });
    }
}
```

```csharp godot-csharp file=TurretControls.cs project=accumulate
public struct TurretInput : IInput
{
    [Accumulate] public float Turn;                     // how far, since the last tick
    [Accumulate] public bool Fire;                      // true in one tick
}

public partial class TurretControls : Node              // plain Godot, as each event comes
{
    public override void _UnhandledInput(InputEvent @event)
    {
        if (@event is InputEventMouseMotion moved)
            Session.SetInput(new TurretInput { Turn = -moved.Relative.X * 0.1f });
        else if (@event.IsActionPressed("ui_accept"))
            Session.SetInput(new TurretInput { Fire = true });
    }
}
```

The simulation has a say in how far it turns:

```csharp unity project=accumulate
public class Turret : SimulatedIdentity
{
    public float yaw;
    public int shots;

    [Simulate]
    void OnTick(in TurretInput input)
    {
        yaw += Mathf.Clamp(input.turn, -4f, 4f);        // no faster than 4 degrees a tick
        transform.localRotation = Quaternion.Euler(0f, yaw, 0f);
        if (input.fire) shots++;
    }
}
```

```csharp godot-csharp file=Turret.cs project=accumulate
public partial class Turret : SimulatedIdentity
{
    public float Yaw;
    public int Shots;

    [Simulate]
    void OnTick(in TurretInput input)
    {
        Yaw += Mathf.Clamp(input.Turn, -4f, 4f);        // no faster than 4 degrees a tick
        Quaternion = new Quaternion(Vector3.Up, Mathf.DegToRad(Yaw));
        if (input.Fire) Shots++;
    }
}
```
:::

:::unreal
```cpp unreal file=Turret.h project=accumulate
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Turret.generated.h"

USTRUCT(BlueprintType)
struct FTurretInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, meta = (Accumulate)) float Turn = 0;         // how far, since the last tick
	UPROPERTY(BlueprintReadWrite, meta = (Accumulate)) bool bFire = false;     // true in one tick
};

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float Yaw = 0;
	UPROPERTY() int32 Shots = 0;

	virtual void Tick(float DeltaSeconds) override;                            // plain Unreal, every frame

	SIMULATE(WithOwner) void Aim(const FTurretInput& In)                       // the owner's, on every machine
	{
		Yaw += FMath::Clamp(In.Turn, -4.0f, 4.0f);                             // no faster than 4 degrees a tick
		SetActorRotation(FRotator(0, Yaw, 0));
		if (In.bFire) Shots++;
	}
};
```

The Actor's own `Tick`, on its player's machine, sets it:

```cpp unreal file=Turret.cpp project=accumulate
#include "Turret.h"

#include "GameFramework/PlayerController.h"

void ATurret::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!IsOwner() || !Player) return;
	float X = 0, Y = 0;
	Player->GetInputMouseDelta(X, Y);
	FTurretInput In;
	In.Turn = X;                                                               // this frame's
	In.bFire = Player->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	Session::SetInput(In);
}
```
:::

:::godot
```gdscript godot file=turret_input.gd project=accumulate
class_name TurretInput
extends SimulatedInput

#@accumulate   # how far, since the last tick
var turn := 0.0
#@accumulate   # true in one tick
var fire := false
```

`Purr.set_input` takes what is in such a field and leaves zero in your object, so you only ever add to it:

```gdscript godot file=turret_controls.gd project=accumulate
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

```gdscript godot file=turret.gd project=accumulate
class_name Turret
extends SimulatedIdentity

var yaw := 0.0
var shots := 0


#@simulate
func _aim(_delta: float, input: TurretInput) -> void:
	yaw += clampf(input.turn, -4.0, 4.0)                # no faster than 4 degrees a tick
	quaternion = Quaternion(Vector3.UP, deg_to_rad(yaw))
	if input.fire:
		shots += 1
```
:::

:::web
```ts web file=turret.ts project=accumulate
import { accumulate, type i32, Input, Quat, simulate, Simulated } from "@purrnet/cheetah";

export class TurretInput extends Input {
    @accumulate turn = 0;                               // how far, since the last tick
    @accumulate fire = false;                           // true in one tick
}

export class Turret extends Simulated {
    yaw = 0;
    shots: i32 = 0;

    @simulate aim(input: TurretInput) {
        this.yaw += Math.max(-0.07, Math.min(0.07, input.turn)); // no faster than 4 degrees a tick
        this.rotation = Quat.euler(0, this.yaw, 0);
        if (input.fire) this.shots++;
    }
}
```

`sim.setInput` takes what is in such a field and leaves zero in your object, so you only ever add to it:

```ts web file=main.ts project=accumulate
import { Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { TurretInput } from "./turret.js";

const sim = await Simulation.load(game, { start: true });
const input = new TurretInput();
addEventListener("mousemove", e => { input.turn -= e.movementX * 0.005; });
addEventListener("mousedown", () => { input.fire = true; });

function frame() {
    sim.setInput(input);
    sim.frame();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
```
:::

For plain mouse look, keep sending where they face, marked absolute, as above. An input that comes late then costs
nothing, as the next one says it all. Adding up is for taps, and for movement the simulation has a say in: a turn limit,
recoil, a weapon that is heavy to swing.

### Several inputs

A game can have as many inputs as it has things to say: how a player moves in one, where they aim in another. Each is set
on its own, by whichever of your scripts knows it, and setting one leaves the others as they were.

:::godot
Each is a script of its own, here how they move:

```gdscript godot file=move_input.gd project=severalinputs
class_name MoveInput
extends SimulatedInput

var direction := Vector2.ZERO
var jump := false
```

And where they aim:

```gdscript godot file=aim_input.gd project=severalinputs
class_name AimInput
extends SimulatedInput

#@absolute
var yaw := 0.0
var fire := false
```

:::

Simulated code takes those it wants, in any order:

```csharp unity file=Hover.cs project=severalinputs
public struct MoveInput : IInput
{
    public Vector2 direction;
    [DontExtrapolate] public bool jump;
}

public struct AimInput : IInput
{
    [Absolute] public float yaw;
    [DontExtrapolate] public bool fire;
}

public class Hover : SimulatedIdentity
{
    public int shots;

    [Simulate]
    void Move(in MoveInput move)                        // only how they move
    {
        transform.localPosition += new Vector3(move.direction.x, 0f, move.direction.y) * 5f * Match.deltaTime;
    }

    [Simulate]
    void Shoot(in AimInput aim, in MoveInput move)      // both
    {
        transform.localRotation = Quaternion.Euler(0f, aim.yaw, 0f);
        if (aim.fire && !move.jump) shots++;
    }
}
```

```csharp godot-csharp file=Hover.cs project=severalinputs
public struct MoveInput : IInput
{
    public Vector2 Direction;
    [DontExtrapolate] public bool Jump;
}

public struct AimInput : IInput
{
    [Absolute] public float Yaw;
    [DontExtrapolate] public bool Fire;
}

public partial class Hover : SimulatedIdentity
{
    public int Shots;

    [Simulate]
    void Move(in MoveInput move)                        // only how they move
    {
        Position += new Vector3(move.Direction.X, 0f, move.Direction.Y) * 5f * Match.DeltaTime;
    }

    [Simulate]
    void Shoot(in AimInput aim, in MoveInput move)      // both
    {
        Quaternion = new Quaternion(Vector3.Up, aim.Yaw);
        if (aim.Fire && !move.Jump) Shots++;
    }
}
```

```gdscript godot file=hover.gd project=severalinputs
class_name Hover
extends SimulatedIdentity

var shots := 0


#@simulate
func _move(delta: float, move: MoveInput) -> void:      # only how they move
	position += Vector3(move.direction.x, 0.0, move.direction.y) * 5.0 * delta


#@simulate
func _shoot(_delta: float, aim: AimInput, move: MoveInput) -> void:  # both
	quaternion = Quaternion(Vector3.UP, aim.yaw)
	if aim.fire and not move.jump:
		shots += 1
```

```cpp unreal file=Hover.h project=severalinputs
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Hover.generated.h"

USTRUCT(BlueprintType)
struct FMoveInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FVector2D Direction = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, meta = (DontExtrapolate)) bool bJump = false;
};

USTRUCT(BlueprintType)
struct FAimInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, meta = (Absolute)) float Yaw = 0;
	UPROPERTY(BlueprintReadWrite, meta = (DontExtrapolate)) bool bFire = false;
};

UCLASS()
class AHover : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Shots = 0;

	SIMULATE(WithOwner) void Move(const FMoveInput& Move)                      // only how they move
	{
		AddActorWorldOffset(FVector(Move.Direction.X, Move.Direction.Y, 0) * 500 * Match::DeltaTime());
	}

	SIMULATE(WithOwner) void Shoot(const FAimInput& Aim, const FMoveInput& Move) // both
	{
		SetActorRotation(FRotator(0, Aim.Yaw, 0));
		if (Aim.bFire && !Move.bJump) Shots++;
	}
};
```

```ts web file=hover.ts project=severalinputs
import { absolute, dontExtrapolate, type i32, Input, Match, Quat, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class MoveInput extends Input {
    direction = Vec2.zero;
    @dontExtrapolate jump = false;
}

export class AimInput extends Input {
    @absolute yaw = 0;
    @dontExtrapolate fire = false;
}

export class Hover extends Simulated {
    shots: i32 = 0;

    @simulate move(move: MoveInput) {                   // only how they move
        this.position = this.position.add(new Vec3(move.direction.x, 0, move.direction.y).scale(5 * Match.deltaTime));
    }

    @simulate shoot(aim: AimInput, move: MoveInput) {   // both
        this.rotation = Quat.euler(0, aim.yaw, 0);
        if (aim.fire && !move.jump) this.shots++;
    }
}
```

Each tick sends the inputs simulated code takes, all in one message of about 1 KB at most. One that nothing takes isn't sent.

### What to know

:::unity unreal godot godot-csharp web
- **The last value you set is what every tick sends**, until you set another. So set totals (the yaw). What the mouse
  moved this frame goes in a field that [adds up](#adding-up-between-ticks).
- **What adds up is in exactly one tick.** When a player's input comes too late for its tick, that tick has zero in the
  field, and one of the player's next inputs has what it missed. It's the same for what the mouse and its wheel moved
  when simulated code reads them itself. A bool is true if any of them was. What you set before
  the match started isn't in it.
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
:::

:::unity godot-csharp
- A field that adds up and has limits (`[Clamp(-30, 30)]`) holds a tick's sum to them, and what is over is gone.
:::

:::unity unreal godot godot-csharp
- The first local sample uses the values still held when the match starts. A press released in
  the menu before the match starts does not carry over. A tap during connection can reach a
  tick before the first frame showing your player.
:::

:::godot
- A field can be a node of the match too (`var target: Player`), and one whose name starts with `_` stays on this machine.
- `Purr.set_input` with an input the running game doesn't have returns `false`, and the Output panel says which one it has.
:::

:::unity
- `SetInput` with any other struct sets nothing, and the Console says which structs the game's inputs are.
:::

:::unreal
- `Session::SetInput` with a struct that isn't the match's input returns `false`, and the Output Log says which one is.
- A pointer to a simulated Actor can be a field (`UPROPERTY() TObjectPtr<AHero> Target;`). A field with no `UPROPERTY` stays
  on this machine.
- In a Blueprint: **Set Input** (Cheetah > Input) in Event Tick, and the event **Simulated Tick (Pilot Input)**, which has the
  struct on its **Input** pin. With no C++, the struct is a Structure you make in the Content Browser, listed the same way.
:::

:::godot-csharp
- `SetInput` with an input the running game doesn't have sets nothing, and the Output panel says which one it has.
:::

:::web
- The fields are copied, so you can keep one object and change it, as above.
- If a press and release both happen while frames stop, changing the object alone loses the press.
  Call `sim.setInput(input)` when the press happens. A later call with `false` leaves that press in the
  next local sample. For keyboard or mouse input, `sample` can also read the button's `down` directly.
- A local sample can still arrive late at the host. A press or an `@accumulate` field is then in a later tick. Use a
  [command](commands.md) for an action that must count one by one.
- `setInput` with anything else throws, and says which classes the game's inputs are.
:::

:::unity godot-csharp web
To have the input read the devices itself as well, give it a sample method (above). It runs once a tick on the player's
machine, after what you set: the fields have your values, and it can change them.
:::

## Where the simulation differs

- **A tick, not a frame.** A key going down is true for one tick. A tap between ticks reaches the next local sample. A key
  let go and pressed again between two ticks goes up in the first and down in the second.
- **Whose input.** In your engine, input is this machine's. In simulated code it is the owner's, on every machine.
- **Losing the focus lets go.** When the game's window loses the focus, every key, mouse button and pad button that is
  held goes up, and stays up until the player presses it again.

:::unity
- **No easing on `GetAxis`.**
- **A joystick's axes use Unity's Windows Xbox pad numbering** on every machine when reading through the legacy Input
  Manager: X and Y for the left stick, the 3rd for both triggers, the 4th and 5th for the right stick, the 6th and 7th
  for the d-pad, and the 9th and 10th for each trigger. Off Windows, Unity numbers some axes differently per driver
  (for example, on macOS the right stick is typically the 3rd and 4th; on Linux the triggers are the 3rd and 6th).
  Use the Input System package for cross-platform gamepad support.
- **The camera's answers are a tick's**: what the owner's machine worked out in the frame its input was taken.
- **A finger lifts as a key does**: seen going up the tick after it lifted. In that tick it comes after the fingers
  still on the screen, so where the first finger lifts while a second holds, `GetTouch(0)` is the second.
  Canceled reads as Ended. A tap within one tick is Began, then Ended the tick after.
- **A key field is the keys it was given by name.** One set on an object purr's build never saw (from an asset
  bundle) is never held.
:::

:::unreal godot godot-csharp
- **One pad a machine.** A second gamepad on one machine isn't read.
:::
