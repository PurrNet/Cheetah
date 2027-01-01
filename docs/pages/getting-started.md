---
title: Your first game
features: [simulated-classes, editor-integration, networking-purrlay]
---

A cube for each player, moved with the arrow keys, played by two people. It takes two scripts and about ten minutes.
Every page is listed in [index.md](index.md).

:::unity
Cheetah supports Unity 2022.3 and newer. Unity 7 is in beta, so support for it is too. You also need
[git](https://git-scm.com/downloads), which Unity installs packages with.
:::

:::godot
You need Godot 4.5 or newer. This guide uses GDScript. For .NET, open
[C# setup](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/csharp/docs/getting-started.md)
and [C# tests](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/csharp/docs/testing.md).
:::

:::godot-csharp
You need Godot's .NET build, 4.5 or newer, and the .NET SDK 8.0.400 or newer (10 or newer for Godot 4.8).
For GDScript, open
[GDScript setup](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/docs/getting-started.md)
and [GDScript tests](https://github.com/PurrNet/Cheetah-Godot/blob/main/addons/purr/docs/testing.md).
:::

:::web
You need [Node.js](https://nodejs.org) 24.22.1 or newer.
:::

:::unreal
You need Unreal Engine 5.6 to 5.9 and its C++ build tools (on Windows, Visual Studio with **Game development with C++**), and a
C++ project: **Tools > New C++ Class** turns a Blueprint project into one. This guide uses C++. A Blueprint can be
simulated too, with the same words ([Simulated scripts](scripts.md)).
:::

## 1. Install

:::unity
In Window > Package Manager, press **+** > **Install package from git URL...** and paste:

```
https://github.com/PurrNet/Cheetah-Unity.git
```

Then choose who connects the players. Your simulated code is the same either way, and you can switch later. If you're not
sure, or have never used [PurrNet Lion](index.md#cheetah-and-lion), choose standalone.

**Standalone**: Cheetah on its own connects the players. Install just Cheetah, and leave any `NetworkManager` and
transport out of the scene. That covers solo play, [relay rooms](network.md#rooms-on-purrnets-relay),
[direct UDP](network.md#your-own-network-no-relay) and [dedicated servers](network.md#dedicated-servers).

**With Lion**: you also use PurrNet Lion, the library with the `NetworkManager`, RPCs and SyncVars. Keep your
[NetworkManager](network.md#a-player-hosted-game-with-networkmanager), transport and lobby. Cheetah detects the Lion package
(called **PurrNet** in the Package Manager, 1.26 or newer) and uses the manager's connection.

- If you don't have Lion yet, install it through the same Package Manager menu. Cheetah never installs or updates it
  for you.
- One version that also supports [Consensus](consensus.md) is
  `https://github.com/PurrNet/PurrNet.git?path=/Assets/PurrNet#v1.27.0-beta.13`.
- Use the package version of Lion. A copy under `Assets/` can cause duplicate player types.

To pin a release, add its tag: `https://github.com/PurrNet/Cheetah-Unity.git#vX.Y.Z` (a tag from
[the releases](https://github.com/PurrNet/Cheetah-Unity/tags)).

For a batch install, add this entry inside the existing `dependencies` object in `Packages/manifest.json`.
Keep the project's other dependencies. It installs the newest release. To pin one, add its tag as above.

```
"dev.purrnet.cheetah": "https://github.com/PurrNet/Cheetah-Unity.git"
```

To see what each attribute and method does as you hover it in your code editor, open **Preferences > External Tools**,
tick **Git packages** and press **Regenerate project files**. Unity leaves packages installed from git out of the C#
projects until you do.

**On first open**, Cheetah writes a language version to `Assets/csc.rsp` and beside each game `.asmdef`
so Unity can compile generic attributes like `[On<T>]`: `-langversion:11` in Unity 6000.5 and newer, and
`-langversion:preview` before that, whose compiler has them only as a preview feature. A project that has `preview`
from an older Unity is moved to `11` when a newer one opens it. If that first open stops on CS0023 errors in
`com.unity.test-framework`, write `-langversion:11` in `Assets/csc.rsp` yourself and open the project again. If your scripts already use them, the log can repeat
`CS8652: The feature 'generic attributes' is currently in Preview` and show `Tundra build failed`.
Unity picks up the new files and recompiles in the same run. Wait for `Tundra build success`.
Unity 2022.3 does this only in a project that has compiled with Cheetah before. If it stops on CS8652 the first time it
opens a project whose scripts already use them, close it and open the project again.
If CS8652 persists, check the affected assembly's `csc.rsp`. Cheetah preserves an explicit language version.

To avoid those messages in a fresh checkout, commit the generated `csc.rsp` files with your scripts.
For a new project created by a script, you can write them [before launching Unity](testing.md#the-assemblies).
:::

:::godot godot-csharp
1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot, open the **AssetLib** tab at the top, press **Import...** and pick the zip. Tick **Ignore Asset Root**,
   then press **Install**. You now have `res://addons/purr/plugin.cfg`, and `res://addons/purrnet`, which signs in to
   purrnet.dev and [links your project](link-project.md).
3. Open **Project > Project Settings > Plugins** and tick **PurrNet Cheetah**.

By hand instead: copy the zip's `addons/purr` and `addons/purrnet` folders into your project's `addons` folder, so that
`res://addons/purr/plugin.cfg` exists. Check there is one copy: `addons/purr/purr/` or `addons/addons/purr/` makes Godot
load the addon twice. Without the editor (a CI runner), see [Testing your game](testing.md).
:::

:::godot-csharp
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
:::

:::web
```
npm create purr my-game
cd my-game
npm install
npm run dev
```

That makes a Vite project with Three.js and a small game in it, and plays it. To draw with
something else, end the first line with `-- --renderer r3f` (React Three Fiber), `-- --renderer babylon`
(Babylon.js) or `-- --renderer pixi3d` (PixiJS 3D), or for a 2D game `-- --renderer pixi` (PixiJS) or `-- --renderer phaser` (Phaser). This page writes a
game of its own in its place: delete `src/runner.ts` and `src/controls.ts`, and keep `npm run dev` running. It builds the game each time
you save, and shows a mistake over the page at its line. To add the game to a Vite project you have, see
[upgrade.md](upgrade.md).
:::

:::unreal
1. Close the editor. Beside your `.uproject`, make a `Plugins` folder if there is none.
2. Extract [the plugin's zip](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-unreal-plugin.zip) into it.
   You now have `Plugins/Purr/Purr.uplugin`.
3. In your game module's `Build.cs`, add a line to the constructor: `PublicDependencyModuleNames.Add("Purr");`
4. Open the project and accept to rebuild its modules. Under **Edit > Plugins**, **PurrNet Cheetah** is ticked.

With git instead of the zip, from the project's folder:

```sh
git clone --depth 1 https://github.com/PurrNet/Cheetah-Unreal.git Plugins/Purr
```
:::

The first build downloads `purr`, the program that builds your game, at the version that fits (about 70 MB).
:::unity
Play waits until it is there.
:::
:::godot godot-csharp
The **Cheetah** panel at the bottom of the editor shows how far it is, and you can go on meanwhile.
:::
:::web
The build waits until it is there.
:::
:::unreal
The editor's status bar shows how far it is, and Play waits until it is there.
:::

## 2. Write a simulated script

A player who moves with the arrow keys.

:::unity godot-csharp
Save it as `Mover.cs`:
:::

:::godot
Save it as `mover.gd`:
:::

:::web
Save it as `src/mover.ts`:
:::

:::unreal
In the editor, open **Tools > New C++ Class**, press **All Classes**, pick **SimulatedActor**, and name the class `Mover`.
Give `Mover.h` this text, and leave only the line `#include "Mover.h"` in `Mover.cpp`:
:::

```csharp unity
using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    public float speed = 5;

    // Once a tick, on every machine, with the input of the player who owns this object
    [Simulate]
    void Move()
    {
        var input = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
        transform.localPosition += input.normalized * speed * Match.deltaTime;
    }
}
```

```gdscript godot file=mover.gd
class_name Mover
extends SimulatedIdentity

@export var speed := 5.0


# Once a tick, on every machine, with the input of the player who owns this node
#@simulate
func _move(delta: float) -> void:
	var input := Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	advance(input, delta)


# A helper that simulated code calls. Its name has no `_` in front
func advance(direction: Vector2, delta: float) -> void:
	position += Vector3(direction.x, 0.0, direction.y) * speed * delta
```

```csharp godot-csharp file=Mover.cs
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

```ts web file=mover.ts
import { Input, Match, simulate, Simulated, Vec2, Vec3, type Devices } from "@purrnet/cheetah";

// What a player presses, read on their machine each tick and sent to the match
export class Controls extends Input {
    move = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.rightArrow.pressed ? 1 : 0) - (k.leftArrow.pressed ? 1 : 0),
            (k.upArrow.pressed ? 1 : 0) - (k.downArrow.pressed ? 1 : 0));
    }
}

export class Mover extends Simulated {
    speed = 5;

    // Once a tick, on every machine, with the input of the player who owns this object
    @simulate move(controls: Controls) {
        const input = new Vec3(controls.move.x, 0, -controls.move.y);
        if (input.lengthSq() > 0) this.position = this.position.add(input.normalized().scale(this.speed * Match.deltaTime));
    }
}
```

```cpp unreal file=Mover.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Mover.generated.h"

UCLASS()
class AMover : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Speed = 500;

	// Once a tick, on every machine, with the input of the player who owns this Actor
	SIMULATE(WithOwner) void Move()
	{
		FVector Way = FVector::ZeroVector;
		if (Input::IsKeyDown(EKeys::Up)) Way.X += 1;
		if (Input::IsKeyDown(EKeys::Down)) Way.X -= 1;
		if (Input::IsKeyDown(EKeys::Right)) Way.Y += 1;
		if (Input::IsKeyDown(EKeys::Left)) Way.Y -= 1;
		AddActorWorldOffset(Way.GetSafeNormal() * Speed * Match::DeltaTime());
	}

	// It goes when its player leaves
	ON(PlayerLeft) void Leave(FPlayerID Player)
	{
		if (OwnerId == Player) Destroy();
	}
};
```

A {{simulated-class}} is part of the match. The server is in charge of it, your own moves show at once, and every
machine ends up with the same result.

:::godot
The match runs the function under `#@simulate` every tick. To Godot that line is a comment, and Cheetah reads it: it is one
of the [attributes](scripts.md#attributes) that say what a function or a field is for.
:::

:::godot godot-csharp
The match reads Input Map actions as Godot's `Input` has them on the player's machine. For a scripted press in GDScript,
call `Input.action_press("ui_right")`, and `Input.action_release("ui_right")` after the match has advanced. For a key
that `Input.is_key_pressed` reads, send an `InputEventKey` with `physical_keycode` and `pressed = true` through
`Input.parse_input_event()`.
:::

Something has to make a player for each person who joins.

:::unity godot-csharp
Save it as `Spawner.cs`:
:::

:::godot
Save it as `spawner.gd`:
:::

:::web
Save it as `src/spawner.ts`:
:::

:::unreal
Make another class the same way, named `Spawner`, with this in `Spawner.h`:
:::

```csharp unity
using PurrNet.Cheetah;
using UnityEngine;

public class Spawner : SimulatedIdentity
{
    public Mover playerPrefab;
    public int joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Mover>(e.player, out _)) return; // They came back, and still have theirs

        var body = Instantiate(playerPrefab, new Vector3(joined * 2, 0, 0), Quaternion.identity);
        // Set any initial fields here, before giving ownership.
        body.GiveOwnership(e.player); // Their input steers it
        joined++;
    }
}
```

```gdscript godot file=spawner.gd
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


#@on(Simulated.player_joined)
func _join(player: int) -> void:
	for mover: Mover in Simulated.find_all(Mover):
		if mover.owner_id == player:
			return   # They came back, and still have theirs

	var body := player_scene.instantiate() as Mover
	body.position = Vector3(joined * 2.0, 0.0, 0.0)
	body.give_ownership(player)   # Their input moves it
	add_sibling(body)
	joined += 1
```

```tscn godot support file=player.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://mover.gd" id="1"]
[sub_resource type="BoxMesh" id="m"]

[node name="Player" type="Node3D"]
script = ExtResource("1")

[node name="MeshInstance3D" type="MeshInstance3D" parent="."]
mesh = SubResource("m")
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

```ts web file=spawner.ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Mover } from "./mover.js";

export class Spawner extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const mover of Mover.findAll())
            if (mover.owner === e.player) return;   // They came back, and still have theirs

        Mover.spawn({ position: new Vec3(Spawner.joined * 2, 0, 0), owner: e.player });   // Their input moves it
        Spawner.joined += 1;
    }
}
```

```cpp unreal file=Spawner.h
#pragma once

#include "CoreMinimal.h"
#include "Mover.h"
#include "Spawner.generated.h"

UCLASS()
class ASpawner : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TSubclassOf<AMover> PlayerClass;
	UPROPERTY() int32 Joined = 0;

	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		for (AMover* Theirs : Match::FindAll<AMover>())
		{
			if (Theirs->OwnerId == Player) return; // They came back, and still have it
		}

		AMover* Mover = Match::Spawn(PlayerClass, FVector(0, Joined * 200, 50));
		// Set any initial fields here, before giving ownership
		Mover->GiveOwnership(Player); // Their input steers it
		Joined++;
	}
};
```

Fields are the match's state. They are the same on every machine, rolled back with the match and checked each tick.

:::unity
`Match.deltaTime` in a simulated method is the tick's length.
:::

:::web
A page has no scene to put a spawner in, so the match hears the join in a `static` method: one for the whole match,
whatever entities there are. Its `static` field is the match's too.
:::

:::unreal
Those are the ones with `UPROPERTY`. `Match::DeltaTime()` in a simulated method is the tick's length.
:::

:::unity
To spawn players with no code, use **Add Component > PurrNet Cheetah > Player Spawner** in place of this class. It has a
prefab, spawn points, and what happens when a player leaves.
:::

:::godot godot-csharp
To spawn players with no code, add a **PurrPlayerSpawner3D** node in place of this class. It has a player scene, spawn
points, and what happens when a player leaves.
:::

:::unreal
To spawn players with no code, drag **Purr Player Spawner** into the level from **Place Actors > PurrNet Cheetah** in
place of this class, and set its **Player Class**. Players appear at the level's Player Starts, or at points of its own.
:::

:::unity
## 3. Set up the scene

1. Make a cube, add `Mover`, and drag it into the Project window to make a prefab. Delete it from the scene.
2. Make an empty GameObject, add `Spawner`, and set its **Player Prefab** to the cube's prefab.
3. Save the scene.

### With Lion

If your scene already has a configured `NetworkManager`, keep it and go to step 4.
For a new project, set up two players on one computer with Lion's UDP transport.

1. Create an empty GameObject. Add **UDP Transport** first, then **Network Manager**.
2. In the Project window, choose **Create > PurrNet > Network Rules**. Drag the new asset into
   **Network Rules** on the manager to reveal its other settings.
3. Assign the UDP Transport component to the manager's **Transport** field. Keep the address
   `127.0.0.1` and port `5000` on the transport. Save the scene.

### Standalone

1. Add **GameObject > PurrNet Cheetah > Runner**. It plays the match on this machine, and its start flags start one when
   you press Play.
2. Save the scene. Leave the manager and transport out of it: [a room code](#online-with-a-room-code) is all players need.
:::

:::godot godot-csharp
## 3. Make the scenes

1. **The player**: a new scene with a `Node3D` root named `Player`. Add a `MeshInstance3D` child and give it a
   **New BoxMesh**. Attach the mover script to the root. Save it as `player.tscn`.
2. **The level**: a new scene with a `Node3D` root named `Main`. Add a `Camera3D` at (0, 8, 8), turned -45 degrees
   around X, and a `DirectionalLight3D`.
3. Add a `Node3D` child named `Spawner` and attach the spawner script. Drag `player.tscn` onto its **Player Scene**.
4. Save it as `main.tscn` and make it the main scene: right-click it in the FileSystem dock > **Set as Main Scene**.
:::

:::web
## 3. Draw it

The page draws the match with Three.js: a model for each `Mover`, moved by the match each frame. Replace
`src/main.ts` with:

```ts web file=main.ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";   // written by the build
import { Mover } from "./mover.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
scene.add(new THREE.HemisphereLight("#ffffff", "#334455", 3));
const camera = new THREE.PerspectiveCamera(50, canvas.clientWidth / canvas.clientHeight, 0.1, 100);
camera.position.set(0, 8, 8);
camera.lookAt(0, 0, 0);

// Starts a match on this page, as its host. Without `start`, the page is in no match until it calls Session
const sim = await Simulation.load(game, { scene, canvas, start: true });

// A model for each Mover, yours in another colour
const box = new THREE.BoxGeometry();
sim.models(Mover, (mover) => new THREE.Mesh(box, new THREE.MeshStandardMaterial({ color: mover.isOwner ? "#f2a33a" : "#6aa7e8" })));

renderer.setAnimationLoop(() => {
    sim.frame();
    renderer.render(scene, camera);
});
```

The page reads the match and changes nothing of it: it isn't simulated code, so it runs on this machine alone.
:::

:::unreal
## 3. Set up the level

1. Close the editor, build the project in your C++ editor, and open it again. A new class with `UPROPERTY`s needs that.
2. **The player**: make a Blueprint Class of `Mover` (**Add > Blueprint Class > All Classes > Mover**) named `BP_Mover`.
   Add a **Cube** component, so there is something to see. Compile and save.
3. **The level**: drag `Spawner` in from the Content Browser's **C++ Classes**, and set its **Player Class** to `BP_Mover`.
4. Add a **Camera Actor** at (-800, 0, 800), turned down by 45 degrees (Pitch -45), and set its **Auto Activate for Player**
   to **Player 0**, so the view holds still while you move.
5. Save the level.
:::

## 4. Press Play

:::unity
Press **Play**. A match starts when something starts it. The start flags do that here:

- **Standalone**, it's the runner's. The match starts in [your test room](network.md#your-test-room), which other copies of
  your game on this computer join. That takes about a second. No match and no cube means the flags are on **None**, or there
  is no runner in the scene. Set **Hosting Mode** to **Single Player** on the runner for a match with no network.
- **With Lion**, it's the manager's, which start a host in the editor. If your lobby controls startup, use its **Host**
  button or call `networkManager.StartHost()` for a player-hosted match.

Once you join, your cube appears in the middle. Move it with the arrow keys.

The editor builds the game each time you save a script, a prefab or a scene. A build error shows in the Console, at
the line that caused it. Until a prefab has a simulated script on it, a field that names one (`playerPrefab`) is an
error that says so: make the prefab, and the next build has it.

**Commit `Packages/dev.purrnet.cheetah.generated`** with your project. The build writes this folder, and scripts that use
the types in it don't compile in a fresh clone without it. Don't edit it: the next build writes it again.
:::

:::godot godot-csharp
Press **F5**. Your cube is in the middle and the arrow keys move it.

The project's [start flags](network.md#what-starts-a-match) started this match, in the test room of this computer: another
copy of the game you run here joins it. That takes about a second. For a match with no network, set **Project Settings >
Cheetah > Hosting Mode** to **Single Player**.

If `purr` is still downloading, Play waits and starts by itself. If a script has a mistake, the game doesn't start: the
Cheetah panel lists it, and a double-click opens the line.
:::

:::godot-csharp
The first time, build the C# project (`dotnet build`, or Godot's own build) so the simulation's types are there. Play
builds the game, and so do **Project > Tools > Cheetah: Build** and `PurrBuild.new().run(true)` from a script
([Testing your game](testing.md)).

Your simulated C# is read by `purr-cs`, which comes with `purr`: the addon fetches both, and runs `purr-cs.dll` with
your .NET SDK's `dotnet`. Only to use another one, set **Editor Settings > Cheetah > Purr CS Path** (or the `PURR_CS`
environment variable outside the editor) to its `purr-cs.dll`.
:::

:::web
Open the address `npm run dev` printed (`http://localhost:5173`). Your cube is in the middle and the arrow keys move
it. You are playing a match alone, as its host.
:::

:::unreal
Press **Play**. Your cube is in the middle and the arrow keys move it.

The project's [start flags](network.md#what-starts-a-match) started this match, in the test room of this computer: another
copy of the game you run here joins it. That takes about a second. For a match with no network, set **Project Settings >
Plugins > PurrNet Cheetah > Hosting Mode** to **Single Player**.

Play builds the game from your C++ and that level first, and a dialog shows where that takes over half a second. If a line has a
mistake, Play ends and the **Message Log** opens with it: click the link and your code editor is at the line, or the Blueprint
at its node.
:::

## 5. Play with someone

:::unity
### Online, with a room code

With no `NetworkManager` in the scene, this is how a game goes online: one player opens a room and the others type its
code. In the editor it works in a new project as it is, with no account, no linked project and no setting to change. So
does a web build [published to a temporary link](share-link.md). Any other build needs a [linked project](link-project.md), which is free.

```csharp unity file=OnlineMenu.cs
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.UI;

public class OnlineMenu : MonoBehaviour
{
    public Text line;
    public InputField code;

    public void Host() => Session.Open();                      // the Host button: opens a room on PurrNet's relay
    public void Join() => Session.Join(code.text.Trim());      // the Join button: with the code the host's screen shows

    void Update()
    {
        var runner = PurrRunner.current;
        if (runner == null) return;
        line.text = runner.room != "" ? "Room: " + runner.room : runner.message;   // empty until the room is open
    }
}
```

To know how a join went, await it: `var result = await Session.JoinAsync(code.text);`
([Know how a join went](network.md#know-how-a-join-went)).

**Joining keeps the scene you have open** when the match is in it: your menu, your camera and what points at them stay as
they are. A match in another scene loads that one, and a menu goes with its own. To keep a menu then too, call
`DontDestroyOnLoad` on its root object, destroy the copy a loaded scene brings, and remove its handlers in `OnDestroy`.
The sample's `HostJoinMenu.cs` shows how.

The **Host and Join** sample is this menu, ready made. It uses Unity UI: in a minimal Unity 6 project, install
**Unity UI** (`com.unity.ugui` 2.0.0) by package name first.

1. In the Package Manager, select **PurrNet Cheetah**, open **Samples** and import **Host and Join**. Open its
   `HostAndJoin` scene, copy its **Host and Join** object (Ctrl+C), open your own scene, paste it (Ctrl+V) and save.
2. On your scene's runner, set **Start Server Flags** and **Start Client Flags** to **None**: the menu decides now.
3. Press Play. There is no cube: this machine is in no match. Press **Host**. The match starts, and the menu shows its room
   code: rooms work in the editor with nothing set up.
4. For a second player, link a project: in **Project Settings > PurrNet Cheetah**, press **Sign In & Link Free
   Project** ([Link your PurrNet project](link-project.md)). A desktop build can't open or join rooms without one.
5. In **File > Build Profiles**, add your scene to the scene list and make a [development build](dev.md#which-builds-have-dev-code).
6. Press Play, press **Host**, start the player, type the code and press **Join**. A second cube joins.

The same works between two computers anywhere, and nobody opens a port or passes on an IP address. Both need the same
build of the game. No player's machine runs the match, so it goes on when whoever opened it leaves:
[Hosting Mode](network.md#hosting-mode) has the other choices.

**To play with friends now, share a link.** Build for the web and publish it with one command, no account needed:
[A link anyone can play](share-link.md). Adding `?join=` and a room's code to the link puts whoever opens it in that room.

Ports and IP addresses are for a local network and for your own servers: `Session.Open(7777)` and
`Session.Connect("192.168.1.5", 7777)` ([Your own network, no relay](network.md#your-own-network-no-relay)).

### Through Lion's NetworkManager

1. In **File > Build Profiles**, add the scene to the scene list and make a [development build](dev.md#which-builds-have-dev-code).
2. Start the host in the editor as in step 4, then launch the built player on the same computer.
3. With the UDP setup above and the standard start flags, the player connects automatically. If your game
   controls startup, join from your lobby or call `networkManager.StartClient()` in the built player.
   A second cube appears. Each player controls their own cube.

The [NetworkManager guide](network.md#a-player-hosted-game-with-networkmanager) covers connections and player IDs. If your PurrTransport uses **Consensus**, follow the [Consensus room setup](consensus.md).

### Both setups

Rebuild the player after changing a script or scene so the editor and player run the same game.
You can also [build a native dedicated server](network.md#dedicated-servers) and connect to it directly.
:::

:::godot godot-csharp
Add a `CanvasLayer` named `Menu` to `main.tscn`, with this script. Create the controls when the menu enters
the tree. The build instantiates the scene to read it without running the ready callback, so controls created
in field initializers can be left without a parent.
:::

:::godot
Save it as `menu.gd`:
:::

:::godot-csharp
Save it as `Menu.cs`:
:::

:::web
Save this as `src/menu.ts`, and add `import "./menu.js";` at the top of `src/main.ts`:
:::

:::godot godot-csharp web
```gdscript godot file=menu.gd
extends CanvasLayer

var _line: Label
var _code: LineEdit


func _ready() -> void:
	_line = Label.new()
	_line.custom_minimum_size.x = 400
	_line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_code = LineEdit.new()
	var box := VBoxContainer.new()
	add_child(box)
	box.add_child(_line)
	_code.placeholder_text = "Room code"
	box.add_child(_code)
	_button(box, "Host", func() -> void: Session.open())
	_button(box, "Join", func() -> void: Session.join(_code.text.strip_edges()))
	if OS.has_feature("web"):
		_button(box, "Copy Invite", _copy_invite)
	Session.room_changed.connect(func(room: String) -> void:
		if room != "":
			_line.text = "Room: " + room)
	Session.disconnected.connect(func(_reason: Session.Reason, message: String) -> void: _line.text = message)


func _button(box: Control, text: String, pressed: Callable) -> void:
	var button := Button.new()
	button.text = text
	button.focus_mode = Control.FOCUS_NONE   # The arrow keys stay the cube's
	button.pressed.connect(pressed)
	box.add_child(button)


func _copy_invite() -> void:
	if Session.room != "":
		var page: String = JavaScriptBridge.eval("location.origin + location.pathname")
		DisplayServer.clipboard_set(page + "?join=" + Session.room)
```

```csharp godot-csharp file=Menu.cs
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

```ts web file=menu.ts
import { Session } from "@purrnet/cheetah";

const menu = document.createElement("div");
menu.style.cssText = "position: fixed; top: 12px; left: 12px";
const line = document.createElement("div");
const code = document.createElement("input");
code.placeholder = "Room code";
menu.append(line, code, button("Host", () => Session.open()), button("Join", () => Session.join(code.value.trim())));
document.body.append(menu);
Session.onDisconnected(({ reason, message }) => {
    line.textContent = message || (reason === "server-left" ? "The host left." : "Disconnected: " + reason);
});
Session.onRoomChanged(room => { if (room !== "") line.textContent = "Room: " + room; });

function button(text: string, pressed: () => void): HTMLButtonElement {
    const b = document.createElement("button");
    b.textContent = text;
    b.addEventListener("click", () => { pressed(); b.blur(); });   // The arrow keys stay the cube's
    return b;
}
```

It isn't simulated code, so it isn't part of the match: it runs on this machine alone. To know how a join went, you can also
await it: [Know how a join went](network.md#know-how-a-join-went).
:::

:::godot godot-csharp
1. Open **Debug > Customize Run Instances...**, tick **Enable Multiple Instances** and set it to 2.
2. Press Play. Two windows open, and both show two cubes: the [start flags](network.md#what-starts-a-match) put them in one
   match, with no code.

To try the menu as your players use it, clear the flags: in **Project Settings > Cheetah > Testing**, untick everything in
**Start Server Flags** and **Start Client Flags**. Press Play again. Neither window is in a match, so there are no cubes.

1. In one, press **Host**. After a moment it shows a room code, and its cube.
2. In the other, type the code and press **Join**. Both windows now show two cubes.
:::

:::web
1. Open the page in a second browser window. Each plays its own match.
2. In one, press **Host**. After a moment it shows a room code.
3. In the other, type the code and press **Join**. Both windows now show two cubes.
:::

:::unreal
Make a **Widget Blueprint** named `WBP_Menu`, with two Buttons, an Editable Text Box and a Text, and add it to the viewport
from the level's Blueprint (**Create Widget**, **Add to Viewport**, and **Set Show Mouse Cursor** on the Player Controller).
In its graph, get the game instance's **Purr Match** subsystem:

- **Host**'s On Clicked calls **Open Match**. From its **On Opened**, set the Text to **Room**, the room's code.
- **Join**'s On Clicked calls **Join Match**, with the box's text as its **Code**.
- From **On Failed** of both, set the Text to **Message**: why it didn't work.

In C++ they are the same calls, from a widget or any other code of yours:

```cpp unreal fragment
UPurrMatch* Match = GetGameInstance()->GetSubsystem<UPurrMatch>(); // #include "PurrMatch.h"
Match->Open();                                                     // the Host button: opens a room on PurrNet's relay
Match->Join(Code->GetText().ToString());                           // the Join button: with the code the host's screen shows
Line->SetText(FText::FromString(Match->GetRoom()));                // each frame: empty until the room is open
```

To know how a join went in C++ too, give it a callback: [Know how a join went](network.md#know-how-a-join-went). A menu isn't
simulated code, so it isn't part of the match: it runs on this machine alone.

1. Press Play once, so the match of this level is built. Stop.
2. Beside the Play button, open the menu and pick **Standalone Game** twice. Two windows open, and both show two cubes: the
   [start flags](network.md#what-starts-a-match) put them in one match, with no code.

To try the menu as your players use it, clear the flags: in **Project Settings > Plugins > PurrNet Cheetah > Testing**, untick
everything in **Start Server Flags** and **Start Client Flags**. Start the two again. Neither is in a match, so there are no
cubes.

1. In one, press **Host**. After a moment it shows a room code, and its cube.
2. In the other, type the code and press **Join**. Both windows now show two cubes.
:::

:::godot godot-csharp web unreal
The same works between two computers anywhere: the room is on PurrNet's relay, so nobody opens a port. Both machines
need the same build of the game. A Join from another is refused with a sentence that says so.
:::

:::godot web
**To play with friends now, share a link.** Publish a web build with one command, no account needed:
[A link anyone can play](share-link.md). Adding `?join=` and a room's code to the link puts whoever opens it in that room.
:::

:::godot
The menu's **Copy Invite**, which only a web build shows, copies that link.
:::

:::godot godot-csharp
**Before you export the game**, clear the start flags as above, so the menu decides, and
[link a free PurrNet project](link-project.md) at the top of the **Cheetah** panel, at the bottom of the editor. Rooms
without one work only while you play from the editor. [Where a match is played](network.md) has the local network and dedicated servers.
:::

:::web
**Before you release the page**, give `Simulation.load` your free PurrNet project's key
([Link your PurrNet project](link-project.md)). Rooms without one
work on the dev server's pages and in a temporary link only. [Where a match is played](network.md) has the rest.
:::

:::unreal
**To play with friends**, first set **Project Settings > Maps & Modes > Game Default Map** to the level you saved: a packaged
game opens that one, and clear the start flags as above, so the menu decides. Then package the game (**Platforms > Windows >
Package Project**), zip the folder and send it: everybody needs that same build. To try it with no account, set **Project
Settings > Plugins > PurrNet Cheetah > Hosting Mode** to **Player Hosted** before you package. Rooms that nobody hosts need a
free PurrNet project in a packaged game: [Link your PurrNet project](link-project.md) has the steps.
:::

## Before you write more

- **Simulated code changes only the match.** What only this machine shows (an animation, a sound, particles, UI) goes
  in a {{view-method}}, which runs every frame, or once from inside a simulated method
  ([What only this machine shows](views.md)).
- **A {{local-field}} is this machine's own.** It isn't sent, rolled back or checked. Every other field is the
  match's ([Simulated scripts](scripts.md)).
- **Plain scripts read the match and change nothing of it.** A HUD reads a simulated object's public fields as this
  frame shows them; to change something it sends a command ([Commands](commands.md)).
:::unity
- **A class with a `View(...)` is `partial`.**
- **A `float` a plain script reads is blended** between the last tick and this one, as a transform is shown gliding:
  a timer that goes from 0.1 back to 60 reads values in between for a frame. What a HUD must show exactly goes in an
  `int` (seconds left), which isn't blended.
- **A new object's values go on the lines right after `Instantiate`.** `var shot = Instantiate(prefab, ...);
  shot.direction = facing;` sets them as it is made ([Spawning](spawning.md)).
- **Built-in events are in `Events`**: `[On<Events.PlayerJoined>]`, `Events.PlayerLeft`, `Events.Spawned`,
  `Events.Touched` (a collision or a trigger). Your own are structs that implement `IEvent`, sent with
  `entity.Send(new Hit { damage = 1 })` or `Match.Send(...)` and heard with `[On<Hit>]` at the end of the tick it
  was sent in ([Events](events.md)).
- **What starts a match**: the runner's start flags or your code. Set the flags to **None** before you release a game whose
  menu decides ([What starts a match](network.md#what-starts-a-match)).
- **Which scenes the match plays**: the build's first in a player, the ones you have open in the editor. See
  [Which scenes a match plays](scenes.md) before a game with a menu scene or several levels.
- **Ambiguous names (CS0104).** `PurrNet.Cheetah` shares `Math` with `System`, `Path`, `File` and
  `Directory` with `System.IO`, and `Button` and `Scene` with Unity. In a plain script, write the full
  name, such as `System.Math.Abs(x)`, or add an alias such as `using Path = System.IO.Path;` or
  `using Scene = UnityEngine.SceneManagement.Scene;`.
:::
:::godot
- **Set everything on a new node before `add_child`.** Its position, its fields and its owner
  ([Spawning](spawning.md)).
:::
:::godot-csharp
- **A class with a `View(...)` is `partial`.**
- **Set everything on a new node before `AddChild`.** Its position, its fields and its owner
  ([Spawning](spawning.md)).
- **A `[Command]` that plain code calls is `public` or `internal`**, as is its class; otherwise the build fails with
  `PGC0008`.
:::
:::web
- **A new entity's values go in `spawn`.** `Mover.spawn({ position, owner })` sets them as it is made
  ([Spawning](spawning.md)).
:::
:::unreal
- **`Tick` and `BeginPlay` are Unreal's own.** They run on this machine and show the match: writing a match field there is
  an error that says so.
- **What a `Match::Spawn` made gets its values on the lines right after it**: its fields, its scale and its owner
  ([Spawning](spawning.md)).
- **Lengths are centimeters and angles degrees**, X is forward and Z up, as everywhere in Unreal.
:::
- **Errors say what to write.** A line simulated code can't run is refused with the fix, at its line.

## Next steps

:::godot godot-csharp web
- [Making your scripts simulated](porting.md): bring a game you already have.
:::
:::unity
- **Existing scripts**: select them in the Project window, then right-click > **PurrNet Cheetah > Make
  Simulated...**. It shows every change before it writes anything, and lists what it left for you
  ([Making your scripts simulated](porting.md)).
- **Inspector**. Look for an **S** on [component headers](hints.md).
  In Play its fields are the match's: change one there and the match goes on with it.
- **Physics**: your colliders are the match's as you made them. A body the match moves is a `PurrRigidbody` (Add
  Component > PurrNet Cheetah > Purr Rigidbody; in 2D, `PurrRigidbody2D`), with the fields and members of Unity's
  `Rigidbody`; an object with Unity's own `Rigidbody` stays Unity's, outside the match. Right-click a `Rigidbody`
  to make it the match's ([Physics](physics.md), [2D physics](physics2d.md)).
:::
:::godot godot-csharp web
- [Simulated scripts](scripts.md): what a simulated script may hold and do.
- [Physics](physics.md) and [2D physics](physics2d.md): bodies that fall and collide.
:::
:::unreal
- [Simulated scripts](scripts.md): what a simulated class or Blueprint may hold and do.
- [Physics](physics.md): bodies that fall and collide.
:::
- [A whole small game](shooter.md): players, shots, hits, a score, a HUD and effects.
