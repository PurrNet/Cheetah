<!-- Written by the framework's docs tool from its shared page input.md: edit that page and write it again, not this file. -->

# Input in a simulated game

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

```csharp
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

In a game of one player that is the player's. In a game of several, give each player's object its owner where you
make it. Its children get the same owner ([Owners](spawning.md#its-children-get-the-owner-too)), so a hand or a weapon
under it reads that player's input too:

```csharp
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

When a player leaves, they let go of everything they held, on that tick: for an object they still own a held key or
button goes up, as if they had released it, and an input's fields are back at their defaults. A field marked
absolute (where they aim, the weapon they chose) keeps its last value, unless it is a button.
To take the object out of the match, see
[Removing it when they leave](spawning.md#removing-it-when-they-leave).

A `[View]` method reads **this machine's** input, this frame's: it only shows.

To skip objects nobody owns, mark the method `[Simulate, With<Owner>]`.

A menu button that changes the match sends a command instead: [Commands](commands.md).

## What a cheater can send

A player's machine sends its input, so a changed game can send any number. Every machine repairs what comes in before your
code reads it:

- **Never NaN or infinity**: each becomes 0.
- **Sticks, triggers and keys stay in range**: each axis from -1 to 1, a trigger from 0 to 1.
- **What has no range isn't cut**: how far the mouse moved, where it points, and the camera.

The range is each axis's own. W and D held together are `(1, 1)`, which is longer than 1, so limit the length where
diagonal movement shouldn't be faster. Check rules, like a cooldown or a price, in the match.

**An Input System action is limited by its bindings.** One whose bindings are all sticks, triggers, keys and buttons gives -1
to 1 an axis. One with the mouse, a position, or a processor that makes it larger (`Scale` above 1) can give any number. The build
reads this from your `.inputactions` files, so rebind while playing to controls of the same kind: a stick's action rebound
to the mouse is cut at 1. Where the build can't tell which action you read, it hints at the line (PCS0943).

**Your own input's fields have no range until you give one.** Write it on the field:

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

## Your own input

Input of your own (where the mouse points, a stick and a button read together) is a type the player's machine fills
from its `Devices` once a tick. The match sends it and hands it to a tick method of the objects that player owns.
Each button has `pressed` (held at any time since the last tick), `down` (going down this tick) and `up` (going up
this tick).

```csharp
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

`Devices` has the `keyboard` (each key by its place: `w`, `space`, `leftShift`, `upArrow`, `digit1`...), the `mouse`
(`left`, `right`, `middle`, `position`, `delta`, `scroll`), the first `gamepad`, the `touchscreen` and the `pointer`.
When a guest predicts another player's input, a field marked `[Absolute]` (a point in the world) keeps its last value,
one marked `[DontExtrapolate]` goes back to its default at once, one marked `[Accumulate]` has zero, and the others go
back to their defaults after 0.15 seconds, so a held button doesn't stay held.

## Hold to charge, release to launch

Use `[Absolute]` when you compare a held button with a value saved in the simulation and only a real release
should launch. Other machines will keep charging until they hear that the player let go.

```csharp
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

## Guess less of another player's input

A guest guesses that another player still holds what they last held, so one who lets go is shown going a little too far.
`Extrapolate` changes the guess. It runs on other players' input before each guessed tick, and never on real input. This
one fades their movement out:

```csharp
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

`Extrapolate` works from the input's own fields alone. To not guess others at all, see
[Other players overshoot when they stop](settings.md#other-players-overshoot-when-they-stop).

## Input from your own script

When a value is worked out by your own code (mouse look with your own smoothing, an on-screen joystick, an aim
assist), that code sets the input itself:

```csharp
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

Simulated code takes it as a parameter:

```csharp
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

A headset, a hand or anything else that's tracked goes in a `TrackedTransform`: [VR](vr.md).

### Adding up between ticks

Frames and ticks don't line up: a tick can cover several frames, and a frame several ticks. That matters for what
**happened** in a frame: how far the mouse moved, how many steps the wheel turned, a tap. Mark such a field
`[Accumulate]`. Each time you set the input it's added to what waits, the next tick takes the whole sum, and the tick
after that has zero (`false` for a bool). So give it what is new in this frame, and never keep a total or reset one.

```csharp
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

The simulation has a say in how far it turns:

```csharp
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

For plain mouse look, keep sending where they face, marked absolute, as above. An input that comes late then costs
nothing, as the next one says it all. Adding up is for taps, and for movement the simulation has a say in: a turn limit,
recoil, a weapon that is heavy to swing.

### Several inputs

A game can have as many inputs as it has things to say: how a player moves in one, where they aim in another. Each is set
on its own, by whichever of your scripts knows it, and setting one leaves the others as they were.

Simulated code takes those it wants, in any order:

```csharp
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

Each tick sends the inputs simulated code takes, all in one message of about 1 KB at most. One that nothing takes isn't sent.

### What to know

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

- A field that adds up and has limits (`[Clamp(-30, 30)]`) holds a tick's sum to them, and what is over is gone.

- The first local sample uses the values still held when the match starts. A press released in
  the menu before the match starts does not carry over. A tap during connection can reach a
  tick before the first frame showing your player.

- `SetInput` with any other struct sets nothing, and the Console says which structs the game's inputs are.

To have the input read the devices itself as well, give it a sample method (above). It runs once a tick on the player's
machine, after what you set: the fields have your values, and it can change them.

## Where the simulation differs

- **A tick, not a frame.** A key going down is true for one tick. A tap between ticks reaches the next local sample. A key
  let go and pressed again between two ticks goes up in the first and down in the second.
- **Whose input.** In your engine, input is this machine's. In simulated code it is the owner's, on every machine.
- **Losing the focus lets go.** When the game's window loses the focus, every key, mouse button and pad button that is
  held goes up, and stays up until the player presses it again.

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
