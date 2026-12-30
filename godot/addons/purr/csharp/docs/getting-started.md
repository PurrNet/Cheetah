<!-- Written by the framework's docs tool from its shared page getting-started.md: edit that page and write it again, not this file. -->

# Your first game

A cube for each player, moved with the arrow keys, played by two people. It takes two scripts and about ten minutes.
Every page is listed in [index.md](index.md).

You need Godot's .NET build, 4.5 or newer, and the .NET SDK 8.0.400 or newer (10 or newer for Godot 4.8).
For GDScript, open
[GDScript setup](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/docs/getting-started.md)
and [GDScript tests](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/docs/testing.md).

## 1. Install

1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot, open the **AssetLib** tab at the top, press **Import...** and pick the zip. Tick **Ignore Asset Root**,
   then press **Install**. You now have `res://addons/purr/plugin.cfg`, and `res://addons/purrnet`, which signs in to
   purrnet.dev and [links your project](link-project.md).
3. Open **Project > Project Settings > Plugins** and tick **PurrNet Cheetah**.

By hand instead: copy the zip's `addons/purr` and `addons/purrnet` folders into your project's `addons` folder, so that
`res://addons/purr/plugin.cfg` exists. Check there is one copy: `addons/purr/purr/` or `addons/addons/purr/` makes Godot
load the addon twice. Without the editor (a CI runner), see [Testing your game](testing.md).

Then make the project's C# solution, if it has none: **Project > Tools > C# > Create C# solution**. Godot writes
`<your project>.csproj`. Add the `<Import ... />` line to it, before `</Project>`, and keep what Godot wrote around
it: its versions are your Godot's (4.7.2 here; Godot 4.8 writes `net10.0`).

```xml
<Project Sdk="Godot.NET.Sdk/4.7.2">
  <PropertyGroup>
    <TargetFramework>net8.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
    <GodotSharpVersion>4.7.2</GodotSharpVersion>
  </PropertyGroup>
  <Import Project="addons/purr/csharp/PurrNet.Cheetah.Godot.props" />
</Project>
```

It turns on the generic attributes your scripts use (`[On<T>]`), gives them the simulation's types, and adds the
analyzer that underlines a line simulated code can't run as you type it.

Without the editor, save the project above as `Game.csproj` beside `project.godot`. In the latter's
`[dotnet]` section set `project/assembly_name="Game"`. Use the same name throughout. If there's no
solution yet, run these once in the project directory (on .NET 8 or 9 omit `--format sln`).

```sh
dotnet new sln --name Game --format sln
dotnet sln Game.sln add Game.csproj
```

Once you have scripts and a main scene, copy the build script from [Testing your game](testing.md).
Run each step separately and stop on the first failure.

```sh
dotnet build Game.csproj -warnaserror
godot --headless --path . --import
godot --headless --path . --script res://tests/build_game.gd
```

Build before importing so Godot can load C# autoloads on a fresh checkout. After editing only C#,
repeat the first and last steps. The bake reads the compiled assembly. If
`--build-solutions --quit` stalls or reports only a failed editor callback, exit that process before
running these steps so the two builds don't compete for the same files. Read compiler warnings in
the .NET output and simulation errors in the last step.

A game's simulation is written in one language: simulated C# and simulated GDScript in one project is refused, naming
both sets of files. Plain scripts mix freely: a GDScript menu over a C# simulation, a C# HUD over a GDScript one. A
`.purr` library ([Sharing simulation libraries](shared-libraries.md)) is reachable from both.

The first build downloads `purr`, the program that builds your game, at the version that fits (about 70 MB).
The **Cheetah** panel at the bottom of the editor shows how far it is, and you can go on meanwhile.

## 2. Write a simulated script

A player who moves with the arrow keys.

Save it as `Mover.cs`:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Mover : SimulatedIdentity
{
    [Export] public float Speed = 5f;

    // Once a tick, on every machine, with the input of the player who owns this node
    [Simulate]
    void Move()
    {
        var input = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        Position += new Vector3(input.X, 0f, input.Y) * Speed * Match.DeltaTime;
    }
}
```

A class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes) is part of the match. The server is in charge of it, your own moves show at once, and every
machine ends up with the same result.

The match reads Input Map actions as Godot's `Input` has them on the player's machine. For a scripted press in GDScript,
call `Input.action_press("ui_right")`, and `Input.action_release("ui_right")` after the match has advanced. For a key
that `Input.is_key_pressed` reads, send an `InputEventKey` with `physical_keycode` and `pressed = true` through
`Input.parse_input_event()`.

Something has to make a player for each person who joins.

Save it as `Spawner.cs`:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Mover>(e.Player, out _)) return;   // They came back, and still have theirs

        var body = PlayerScene.Instantiate<Mover>();
        body.Position = new Vector3(Joined * 2f, 0f, 0f);
        body.GiveOwnership(e.Player);   // Their input moves it
        AddSibling(body);
        Joined += 1;
    }
}
```

Fields are the match's state. They are the same on every machine, rolled back with the match and checked each tick.

To spawn players with no code, add a **PurrPlayerSpawner3D** node in place of this class. It has a player scene, spawn
points, and what happens when a player leaves.

## 3. Make the scenes

1. **The player**: a new scene with a `Node3D` root named `Player`. Add a `MeshInstance3D` child and give it a
   **New BoxMesh**. Attach the mover script to the root. Save it as `player.tscn`.
2. **The level**: a new scene with a `Node3D` root named `Main`. Add a `Camera3D` at (0, 8, 8), turned -45 degrees
   around X, and a `DirectionalLight3D`.
3. Add a `Node3D` child named `Spawner` and attach the spawner script. Drag `player.tscn` onto its **Player Scene**.
4. Save it as `main.tscn` and make it the main scene: right-click it in the FileSystem dock > **Set as Main Scene**.

## 4. Press Play

Press **F5**. Your cube is in the middle and the arrow keys move it.

The project's [start flags](network.md#what-starts-a-match) started this match, in the test room of this computer: another
copy of the game you run here joins it. That takes about a second. For a match with no network, set **Project Settings >
Cheetah > Hosting Mode** to **Single Player**.

If `purr` is still downloading, Play waits and starts by itself. If a script has a mistake, the game doesn't start: the
Cheetah panel lists it, and a double-click opens the line.

The first time, build the C# project (`dotnet build`, or Godot's own build) so the simulation's types are there. Play
builds the game, and so do **Project > Tools > Cheetah: Build** and `PurrBuild.new().run(true)` from a script
([Testing your game](testing.md)).

Your simulated C# is read by `purr-cs`, which comes with `purr`: the addon fetches both, and runs `purr-cs.dll` with
your .NET SDK's `dotnet`. Only to use another one, set **Editor Settings > Cheetah > Purr CS Path** (or the `PURR_CS`
environment variable outside the editor) to its `purr-cs.dll`.

## 5. Play with someone

Add a `CanvasLayer` named `Menu` to `main.tscn`, with this script. Create the controls when the menu enters
the tree. The build instantiates the scene to read it without running the ready callback, so controls created
in field initializers can be left without a parent.

Save it as `Menu.cs`:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Menu : CanvasLayer
{
    Label line = null!;
    LineEdit code = null!;

    public override void _Ready()
    {
        line = new Label { CustomMinimumSize = new Vector2(400, 0), AutowrapMode = TextServer.AutowrapMode.WordSmart };
        code = new LineEdit { PlaceholderText = "Room code" };
        var box = new VBoxContainer();
        AddChild(box);
        box.AddChild(line);
        box.AddChild(code);
        AddButton(box, "Host", () => Session.Open());
        AddButton(box, "Join", () => Session.Join(code.Text.StripEdges()));
        Session.RoomChanged += Opened;
        Session.Disconnected += Gone;
    }

    public override void _ExitTree()
    {
        Session.RoomChanged -= Opened;
        Session.Disconnected -= Gone;
    }

    void Opened(string room)
    {
        if (room != "") line.Text = "Room: " + room;
    }

    void Gone(DisconnectReason reason, string message) => line.Text = message;

    static void AddButton(Control box, string text, System.Action pressed)
    {
        var button = new Button { Text = text, FocusMode = Control.FocusModeEnum.None };   // The arrow keys stay the cube's
        button.Pressed += pressed;
        box.AddChild(button);
    }
}
```

It isn't simulated code, so it isn't part of the match: it runs on this machine alone. To know how a join went, you can also
await it: [Know how a join went](network.md#know-how-a-join-went).

1. Open **Debug > Customize Run Instances...**, tick **Enable Multiple Instances** and set it to 2.
2. Press Play. Two windows open, and both show two cubes: the [start flags](network.md#what-starts-a-match) put them in one
   match, with no code.

To try the menu as your players use it, clear the flags: in **Project Settings > Cheetah > Testing**, untick everything in
**Start Server Flags** and **Start Client Flags**. Press Play again. Neither window is in a match, so there are no cubes.

1. In one, press **Host**. After a moment it shows a room code, and its cube.
2. In the other, type the code and press **Join**. Both windows now show two cubes.

The same works between two computers anywhere: the room is on PurrNet's relay, so nobody opens a port. Both machines
need the same build of the game. A Join from another is refused with a sentence that says so.

**Before you export the game**, clear the start flags as above, so the menu decides, and
[link a free PurrNet project](link-project.md) at the top of the **Cheetah** panel, at the bottom of the editor. Rooms
without one work only while you play from the editor. [Where a match is played](network.md) has the local network and dedicated servers.

## Before you write more

- **Simulated code changes only the match.** What only this machine shows (an animation, a sound, particles, UI) goes
  in a `[View]` method (or unmarked `_Process`), which runs every frame, or once from inside a simulated method
  ([What only this machine shows](views.md)).
- **A `[Local]` field is this machine's own.** It isn't sent, rolled back or checked. Every other field is the
  match's ([Simulated scripts](scripts.md)).
- **Plain scripts read the match and change nothing of it.** A HUD reads a simulated object's public fields as this
  frame shows them; to change something it sends a command ([Commands](commands.md)).
- **A class with a `View(...)` is `partial`.**
- **Set everything on a new node before `AddChild`.** Its position, its fields and its owner
  ([Spawning](spawning.md)).
- **A `[Command]` that plain code calls is `public` or `internal`**, as is its class; otherwise the build fails with
  `PGC0008`.
- **Errors say what to write.** A line simulated code can't run is refused with the fix, at its line.

## Next steps

- [Making your scripts simulated](porting.md): bring a game you already have.
- [Simulated scripts](scripts.md): what a simulated script may hold and do.
- [Physics](physics.md) and [2D physics](physics2d.md): bodies that fall and collide.
- [A whole small game](shooter.md): players, shots, hits, a score, a HUD and effects.
