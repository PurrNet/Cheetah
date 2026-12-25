<!-- Written by the framework's docs tool from its shared page shooter.md: edit that page and write it again, not this file. -->

# A whole small game: an arena shooter

Players who move with WASD, shoot with Space, take 3 hits and come back at their spawn point, a score for each, a
HUD and a burst of particles where a shot lands. Four scripts and a scene. Each part says which rule of simulated
code it shows. [Testing it](testing.md) plays it in a test.

## The player

```csharp
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Player : SimulatedRigidBody3D
{
    [Export] public float Speed = 6;
    [Export] public PackedScene ShotScene;
    public int Health = 3;
    public int Score;
    public Vector3 Facing = Vector3.Forward;
    public Vector3 SpawnPoint;

    // Where it was made (by the Spawner, or placed in a scene): where it comes back to
    [On<Events.EarlySpawned>]
    void Begin()
    {
        SpawnPoint = Position;
    }

    // Once a tick, on every machine, for the player who owns this node, with their keys
    [Simulate, With<Owner>]
    void Control()
    {
        var move = Input.GetVector("move_left", "move_right", "move_forward", "move_back");
        var direction = new Vector3(move.X, 0, move.Y);
        LinearVelocity = direction * Speed;
        if (direction != Vector3.Zero) Facing = direction.Normalized();

        if (Input.IsActionJustPressed("fire"))
        {
            var shot = ShotScene.Instantiate<Shot>();
            shot.Position = Position + Facing;
            shot.Direction = Facing;
            shot.Shooter = this;
            AddSibling(shot);
        }
    }

    // Called by a shot that hit this player, inside the tick: true when it was the last of its health
    public bool TakeHit()
    {
        Health -= 1;
        return Health == 0;
    }

    // Once a tick, for every player, owned or not: back to the spawn point at 0 health
    [Simulate]
    void Respawn()
    {
        if (Health > 0) return;
        Health = 3;
        Position = SpawnPoint;
        Entity.Snap(); // shown there at once, not gliding across the arena
    }
}
```

- **Every field is the match's**: health, score, where it faces. They are the same on every machine and rolled back
  with the match.
- **An object is shown gliding** from where it was to where the match has it, between ticks. A jump (a respawn, a
  teleport) is shown at once with `Entity.Snap()`.

- **A method like `TakeHit`** is plain C# that a simulated method calls: it changes the match as the caller does.

- **`With<Owner>`** runs `Control` only for a node a player owns, with that player's keys: each machine steers its own
  player, and the server runs everyone's.
- **`Input.IsActionJustPressed`** is one tick's press, however long the key is held. The actions are the project's
  Input Map.
- **A simulated node is made with `Instantiate<T>()` and `AddSibling`**, and its values are set on the lines between.

## The shot

```csharp
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Shot : SimulatedArea3D
{
    [Export] public float Speed = 12;
    [Export] public PackedScene HitEffect; // a particle scene: only shown, never part of the match
    public float Age;
    public Vector3 Direction;
    public Player Shooter;

    [Simulate]
    void Fly()
    {
        Position += Direction * Speed * Match.DeltaTime;
        Age += Match.DeltaTime;
        if (Age >= 2) QueueFree();
    }

    [On<Events.Touched>]
    void Hit(Events.Touched touched)
    {
        if (touched.Other == Shooter) return;
        if (touched.Other is Player target && target.TakeHit() && Shooter != null) Shooter.Score += 1;
        var point = Position;
        View(() =>
        {
            var burst = HitEffect.Instantiate<Node3D>();
            burst.Position = point;
            AddSibling(burst);
        });
        QueueFree();
    }
}
```

- **`View(() => ...)`** is what only this machine shows: each machine makes the particles once, after the tick has
  run there. What the lambda reads of the match (`point`) is copied at that line. See [Effects](effects.md).
- **`QueueFree()`** takes the shot out of the match on every machine.

- **The match's physics** says what the shot touches: the players' capsules here, where the match has them. See
  [Physics](physics.md).

- The class is `partial` because of `View`.

## Making a player for each person

```csharp
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        foreach (var theirs in FindAll<Player>())
            if (theirs.OwnerId == e.Player) return;   // They came back, and still have it

        var body = PlayerScene.Instantiate<Player>();
        body.Position = SpawnPoint(Joined);
        body.GiveOwnership(e.Player);
        AddSibling(body);
        Joined++;
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Player>())
            if (body.OwnerId == e.Player) body.QueueFree();
    }

    // The arena's four corners, in the order players join
    Vector3 SpawnPoint(int i)
    {
        float x = i % 2 == 0 ? -6 : 6;
        float z = i % 4 < 2 ? -6 : 6;
        return new Vector3(x, 1, z);
    }
}
```

- **A player joining is an event of the match**: its handler runs on every machine as someone joins, the host too, as
  Play starts. Someone who comes back joins again, so it looks for a player of theirs first: a match loaded from a
  checkpoint still has it.
- **`GiveOwnership(player)`** makes the new player theirs: the player's tick then runs with their input.
- **`FindAll<T>()`** is every player in the match, in the same order on every machine.

## The HUD

```csharp
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Hud : CanvasLayer
{
    [Export] public Label Scores;
    [Export] public Label Health;

    public override void _Process(double delta)
    {
        var text = "";
        foreach (var p in Match.FindAll<Player>())
        {
            text += $"Player {p.OwnerId}: {p.Score}\n";
            if (p.IsOwner) Health.Text = $"Health: {p.Health}";
        }
        Scores.Text = text;
    }
}
```

Plain code reads the match's objects as this frame shows them, and changes nothing of the match. `IsOwner` is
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
