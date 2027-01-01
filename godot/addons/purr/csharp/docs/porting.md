<!-- Written by the framework's docs tool from its shared page porting.md: edit that page and write it again, not this file. -->

# Making your scripts simulated

You have a game in Godot's own way, or a script written as Godot's docs have it, and want it in the match. Most of the
script stays as it is: the same `position`, `velocity`, `move_and_slide()`, `Input` and signals. What changes is which code runs
in the match, and which only shows it on this machine.

Make Simulated reads GDScript only. In C#, change the class, mark its methods, and let the build's errors lead you: each
says what to write, and your IDE offers the fix for many.

This script of Godot's own:

```csharp
public partial class Runner : CharacterBody3D
{
    [Export] public float Speed = 5f;
    public int Coins;
    [Export] public Label3D Label;

    public override void _PhysicsProcess(double delta)
    {
        var input = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        Velocity = new Vector3(input.X * Speed, Velocity.Y, input.Y * Speed);
        MoveAndSlide();
    }

    public void Collect()
    {
        Coins++;
        Label.Text = Coins.ToString();
    }
}
```

becomes this one:

```csharp
public partial class Runner : SimulatedCharacterBody3D
{
    [Export] public float Speed = 5f;
    public int Coins;
    [Export] public Label3D Label;

    [Simulate]
    void Move()
    {
        var input = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        Velocity = new Vector3(input.X * Speed, Velocity.Y, input.Y * Speed);
        MoveAndSlide();
    }

    public void Collect()
    {
        Coins++;
        View(() => Label.Text = Coins.ToString());
    }
}
```

## Where to start

1. **Decide what the match is.** Players, enemies, shots, doors, pickups, the score and the round's clock are the match's.
   The HUD, menus, cameras, sounds and particles are this machine's, and their scripts stay plain.
2. **Begin with one script**, the player's. Port it, press Play, then take the next. A project where only some scripts are
   simulated plays, and what isn't simulated yet runs on each machine alone. Physics bodies are the match's from the
   start, so a script that isn't ported yet can't move its body. The build warns of those it finds.
3. **Port together what changes one another.** A coin that adds to a player's score, and the player, are both the match's.
4. **Take out the networking you had.** The match sends itself.

## What each thing becomes

| In Godot | In the match |
|---|---|
| `_PhysicsProcess(double delta)` | A `[Simulate]` method, with `Match.DeltaTime` ([Every tick](scripts.md#every-tick)) |
| `_IntegrateForces(state)` | The same, with `ApplyCentralForce()` and the rest called on the body itself. Godot never calls this one here |
| `_Process(double delta)` that shows things | Stays. It reads the match, and changes nothing of it |
| `_Ready()` that sets the match's fields | An `[On<Events.Spawned>]` method ([When it is made](scripts.md#when-it-is-made-and-destroyed)) |
| `_Input`, `_UnhandledInput` | Read `Input` in a tick. For mouse look, see [Input](input.md) |
| `BodyEntered += Hit` | A handler of the match's contact events ([Physics](physics.md)) |
| `scene.Instantiate<Enemy>()` | The same ([Spawning](spawning.md)) |
| `GetNode<Door>("../Door")` | The same ([A node by its path](spawning.md#a-node-by-its-path)) |
| `GetNode("/root/Main/Door")`, or a path from a node that code made to one of the scene | `GetTree().CurrentScene.GetNode<Door>("Door")` |
| `GetTree().GetNodesInGroup("enemies")` | `FindAll<Enemy>()` |
| `await ToSignal(GetTree().CreateTimer(1), ...)` | The same, in the match's time, in an `async PurrTask` method ([Waiting](coroutines.md)) |
| A `Timer` node | A field counted down in a tick, or the `await` above |
| A tween or an `AnimationPlayer` that shows | In a `View(() => ...)` |
| A tween that moves a platform or a door | Move it in a tick |
| `Rotation += new Vector3(turn, 0, 0)` on something that rolls over, `RotationDegrees.Y` that counts rounds | The same. The match keeps the angles you set as Godot does, on each node whose code reads them back, which adds 28 bytes to it (8 in 2D). `RotateObjectLocal(Vector3.Right, turn)` needs none |
| An `AnimationPlayer` the game depends on | [PurrAnimator](animator.md) |
| A `NavigationAgent3D` that leads a body | [PurrNavigationAgent3D](navigation.md#an-agent) |
| `agent.VelocityComputed += Go` | An `[On<Events.VelocityComputed>]` method. The same for its other signals |
| A button that changes the match | A [command](commands.md) |
| A game manager autoload | A simulated node in the main scene. Its statics are one for the whole match |

### If your game used Godot's multiplayer

| In Godot | In the match |
|---|---|
| `MultiplayerSynchronizer` | Nothing. Remove it: every field of a simulated script is the match's |
| `MultiplayerSpawner` | Nothing. A node simulated code adds is on every machine. For players, a [player spawner](spawning.md) |
| `if (!IsMultiplayerAuthority()) return;` | Nothing. `Input` in simulated code is the owner's, on every machine |
| `SetMultiplayerAuthority(id)` | `GiveOwnership(player)` |
| `[Rpc]` that asks the server | A [command](commands.md) |
| `[Rpc]` that tells everyone | Nothing. Change the field, and show it from `_Process` or an [event](events.md) |
| `ENetMultiplayerPeer` | [Network](network.md) |
| `[Rpc]` code you haven't moved yet | Keeps working, with a [`CheetahMultiplayerPeer`](godot-multiplayer.md) |
