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

In a game of one player that is the player's. In a game of several, give each player's object its owner where you
make it. Its children get the same owner ([Owners](spawning.md#its-children-get-the-owner-too)), so a hand or a weapon
under it reads that player's input too:

```csharp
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

When a player leaves, they let go of everything they held, on that tick: for an object they still own a held key or
button goes up, as if they had released it, and an input's fields are back at their defaults. A field marked
absolute (where they aim, the weapon they chose) keeps its last value, unless it is a button.
To take the object out of the match, see
[Removing it when they leave](spawning.md#removing-it-when-they-leave).

A `[View]` method (or unmarked `_Process`) reads **this machine's** input, this frame's: it only shows.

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

**Your own input's fields have no range until you give one.** Write it on the field:

```csharp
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

## Actions, keys and buttons

Make your actions in **Project Settings > Input Map** and read them in a tick, as usual.

```csharp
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

## The camera and the pointer

```csharp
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

## Your own input

Input of your own (where the mouse points, a stick and a button read together) is a type the player's machine fills
from its `Devices` once a tick. The match sends it and hands it to a tick method of the objects that player owns.
Each button has `pressed` (held at any time since the last tick), `down` (going down this tick) and `up` (going up
this tick).

```csharp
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

`Devices` has the `keyboard` (each key by its place: `w`, `space`, `upArrow`, `digit1`...) and the `mouse` (`left`,
`right`, `middle`, `position`, `delta`). `Sample` may read the Input Map too, as a tick method does
(`Input.GetVector("left", "right", "up", "down")`); one that reads only Godot's `Input` takes no parameter,
`public void Sample()`.

## Guess less of another player's input

A guest guesses that another player still holds what they last held, so one who lets go is shown going a little too far.
`Extrapolate` changes the guess. It runs on other players' input before each guessed tick, and never on real input. This
one fades their movement out:

```csharp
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

## Input from your own script

When a value is worked out by your own code (mouse look with your own smoothing, an on-screen joystick, an aim
assist), that code sets the input itself:

```csharp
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

Simulated code takes it as a parameter:

```csharp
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

A headset, a hand or anything else that's tracked goes in a `TrackedTransform`: [VR](vr.md).

### Adding up between ticks

Frames and ticks don't line up: a tick can cover several frames, and a frame several ticks. That matters for what
**happened** in a frame: how far the mouse moved, how many steps the wheel turned, a tap. Mark such a field
`[Accumulate]`. Each time you set the input it's added to what waits, the next tick takes the whole sum, and the tick
after that has zero (`false` for a bool). So give it what is new in this frame, and never keep a total or reset one.

```csharp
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

```csharp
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

- `SetInput` with an input the running game doesn't have sets nothing, and the Output panel says which one it has.

To have the input read the devices itself as well, give it a sample method (above). It runs once a tick on the player's
machine, after what you set: the fields have your values, and it can change them.

## Where the simulation differs

- **A tick, not a frame.** A key going down is true for one tick. A tap between ticks reaches the next local sample. A key
  let go and pressed again between two ticks goes up in the first and down in the second.
- **Whose input.** In your engine, input is this machine's. In simulated code it is the owner's, on every machine.
- **Losing the focus lets go.** When the game's window loses the focus, every key, mouse button and pad button that is
  held goes up, and stays up until the player presses it again.

- **One pad a machine.** A second gamepad on one machine isn't read.
