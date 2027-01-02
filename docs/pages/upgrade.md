---
title: Installing and upgrading
features: [purr-fetch, editor-integration]
---

The package and the `purr` command go together: `purr` builds your game, and each version of the package fits one
version of it. A released package downloads its own `purr` the first time it's needed, and the build waits for it.
Each version is kept in its own folder under your local application data (`PurrNet/Cheetah/purr/`), so projects on
different versions don't get in each other's way, and a Unity, a Godot and a web project of one version share it.

## Installing

:::unity
In Unity, open **Window > Package Manager**, press **+** > **Install package from git URL...**, and add:

```
https://github.com/PurrNet/Cheetah-Unity.git
```

To pin a specific release, add its tag: `https://github.com/PurrNet/Cheetah-Unity.git#vX.Y.Z` (a tag from
[the releases](https://github.com/PurrNet/Cheetah-Unity/tags)).

Cheetah runs standalone, or with your existing PurrNet Lion package. [Choose your setup](getting-started.md#1-install).
The editor fetches the matching `purr` on first use and shows progress in Background Tasks. Play waits for it.
:::

:::godot godot-csharp
1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot's **AssetLib** tab, press **Import...** and pick the zip. Tick **Ignore Asset Root**, then press
   **Install**.
3. Turn on **Project > Project Settings > Plugins > PurrNet Cheetah**.

To pin a release, copy the addon of its tag (`v0.3.0` here) into your project instead:

```
git clone --depth 1 --branch v0.3.0 https://github.com/PurrNet/Cheetah-Godot.git
cp -R Cheetah-Godot/addons/purr Cheetah-Godot/addons/purrnet <your project>/addons/
```

The addon fetches its `purr` the first time it's needed. The **Cheetah** panel at the bottom of the editor shows how
far it is, and Play waits until it is there.
:::

:::godot-csharp
Then import the addon's props in your `.csproj`, with the .NET SDK 8.0.400 or newer (Godot 4.8 needs
10 or newer, and `net10.0`):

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

It turns on the generic attributes your scripts use (`[On<T>]`), gives them the simulation's types as an assembly of
their own, and adds the analyzer that underlines what simulated code can't run as you type it.
:::

:::unreal
You need Unreal Engine 5.6 to 5.9 and its C++ build tools (on Windows, **Game development with C++** in the Visual Studio
Installer), since a plugin comes as source.

1. Close the editor. Beside your `.uproject`, make a `Plugins` folder where there is none.
2. Extract [the plugin's zip](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-unreal-plugin.zip) into
   it, so that you have `Plugins/Purr/Purr.uplugin`.
3. Open the project, and answer **Yes** where Unreal asks to rebuild the missing modules.

To pin a release, take the plugin of its tag (such as `v0.36.0`) instead:

```
git clone --depth 1 --branch v0.36.0 https://github.com/PurrNet/Cheetah-Unreal.git Plugins/Purr
```

The editor fetches its `purr` as it opens and shows how far it is in the status bar. Play waits until it is there.
:::

:::web
A new project, with a small game that plays:

```
npm create purr my-game
cd my-game
npm install
npm run dev
```

Or in a Vite project you have:

```
npm install @purrnet/cheetah @purrnet/three three
npm install -D @purrnet/vite
```

and add the plugin to `vite.config.ts`:

```ts web fragment
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr()] });
```

The plugin builds the game when the dev server starts, on each save and before `vite build`, and fetches its `purr`
the first time a build needs it. A build that asks while it comes waits for it.

To draw with something else, install its package in place of `@purrnet/three`:

| Package | What it draws with |
|---|---|
| `@purrnet/three` | Three.js 0.170 and newer |
| `@purrnet/r3f` (with `@purrnet/three`) | React Three Fiber 8.13 and newer with React 18, or 9 with React 19 |
| `@purrnet/babylon` | Babylon.js 7.30 and newer |
| `@purrnet/pixi3d` | PixiJS 3D 0.2.1 and newer, with PixiJS 8.24 or newer |
| `@purrnet/pixi` | PixiJS 8 |
| `@purrnet/phaser` | Phaser 3.60 and newer, or 4 |
:::

## Another purr

A `purr` you built yourself, or a cache of your own on a build server, is named here. It must be the version of the
package, or a development build of it: another one is refused, with both versions.

On a build server, or for one run, name it in the `PURR_COMMAND` environment variable. That comes before the project's own
setting. `PURR_TOOLCHAINS` names the folder downloads are kept in.

:::unreal
The setting is **Editor Preferences > Plugins > PurrNet Cheetah > Purr Path**.
:::

:::unity
The setting is in **Project Settings > PurrNet Cheetah**.
:::

:::godot godot-csharp
The setting is **Editor Settings > Cheetah > Purr Path**.
:::

:::godot-csharp
`purr-cs`, which reads your C#, is found beside `purr` or on `PATH`. Name another in **Editor Settings > Cheetah >
Purr CS Path**, or the `PURR_CS` environment variable.
:::

:::web
The setting is `purr({ purr: "<path to bin/purr>" })` in `vite.config.ts`.
:::

## What purr writes

:::unreal
Play lowers your game's C++ and Blueprints and builds them in the project's `Intermediate` folder, which Unreal keeps
out of a package and you keep out of git. Nothing there is yours to edit, and deleting it only makes the next Play build
everything again.
:::

:::unity
The editor builds the game each time a script, a `.purr` file, a prefab or a scene is saved, and writes the C# of
your game's types (its components, singletons, events and commands) into `Packages/dev.purrnet.cheetah.generated`.

That folder is purr's: it changes with your game, and an edit there doesn't last. Each C# file in it starts by saying
so:

```csharp unity fragment
// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets --dev` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
```

Put your own scripts in `Assets`, never in that folder.
:::

:::godot godot-csharp
The built game is in `.godot/purr`, which Godot's own `.godot` folder holds. Nothing there is yours to edit.
:::

:::web
The build writes `src/game` (the game's module and its types, `game.js` and `game.d.ts`) and keeps it out of git. It
changes with your game, and an edit there doesn't last. On a fresh checkout, run `npm run dev` or `vite build` once
before `tsc`, so the types are there.
:::

## Upgrading

:::unreal
Close the editor, delete `Plugins/Purr`, and extract the new version in its place. Extracted over the old one, files the
new version no longer has stay behind, and Unreal compiles them too. Open the project and let Unreal rebuild the
modules: the editor fetches the new version's `purr`. (If you set Purr Path or `PURR_COMMAND`, update it to the matching
version or clear it so the plugin uses its own.)

Where you installed the plugin from **Tools > PurrNet > PurrNet Packages**, press **Update** there instead, and restart
Unreal when it asks.
:::

:::unity
While a newer release is out, the main toolbar has an orange update button beside Cheetah's version (if you
installed from the git URL; a package you added by hand only says that one is out). Press it, or update
the package version in Package Manager (or its tag in `Packages/manifest.json`). The editor fetches the new
version's `purr`, builds the game with it, and writes `Packages/dev.purrnet.cheetah.generated` again as the new
package needs it. (If you set `PURR_COMMAND` or a custom path in Project Settings, update it to the matching version or
clear it so the package uses its own.)

If the editor was open while you upgraded, it does the same by itself: where the folder no longer compiles (it names a
type the new package doesn't have, for example `CS0234: The type or namespace name 'PurrMeshAttribute' does not exist`),
the editor has purr write the folder again, Unity compiles it, and your scripts load. You don't need to do anything.
:::

:::godot godot-csharp
While a newer release is out, the **Cheetah** panel at the bottom of the editor says so. Press **Update**, then **Restart**.
An addon you keep as a Git clone is left alone.

To do it by hand, close Godot, delete `addons/purr` and `addons/purrnet`, and copy the new ones in their place. Copied over the old ones,
files the new version no longer has stay behind, and a C# project then doesn't compile. Open the project: the addon fetches the new version's
`purr`. (If you set Purr Path or `PURR_COMMAND`, update it to the matching version or clear it so the addon uses its own.)
:::

:::web
Move the three packages to the new version together:

```
npm install @purrnet/cheetah@latest @purrnet/three@latest
npm install -D @purrnet/vite@latest
```

The next build fetches the new version's `purr` and writes `src/game` again. (If you set `PURR_COMMAND` or
`purr({ purr })`, update it to the matching version or take it out so the plugin uses its own.)
:::

## From 0.60 and older

:::unity godot godot-csharp unreal
**A spinning body whose weight isn't at its middle** now goes as fast as your code says. Its spin gave it another speed in
the tick it was made and, in 3D, when its colliders changed. Take out what made up for it.
:::

:::unity
**A clip that turns a hitbox on and off**, changes a collider or sets a field of your simulated class now does so in the match
too. Take out the code that made up for it.

**A state that `Play` or `CrossFade` starts** now shows its first frame for a tick before it moves on, as in Unity, so its
clip events, and the hits they time, come a tick later. So does an event at the very start of a state that a transition with
a duration goes to. If a hit has to land when it did, move its event earlier in the clip.

**A state's `normalizedTime`** no longer counts its **Cycle Offset**, as in Unity. Add the offset where your code needs it.

**A transition or `CrossFade` whose duration is a part of a state's length** now goes by that state's **Speed** too, as in
Unity: at a Speed of 2 it takes half as long.

**A state that `Play` or a transition of zero duration leaves** now still fires the clip events of its last tick, as in Unity.

**An Animator state with no clip** now lasts one second, as in Unity, where a transition with an **Exit Time** left it a tick
later. A state's `length` now counts its speed, as in Unity.
:::

:::godot godot-csharp
**A 2D body whose node you turn off and on** now goes on at the speed it had, as in Godot, and no longer starts still. To stop
it, set its `linear_velocity` and `angular_velocity` (`LinearVelocity` and `AngularVelocity` in C#) to zero.

**A state that `play` or `cross_fade` starts** (`Play` and `CrossFade` in C#) now shows its first frame for a tick before it
moves on, so its events, and the hits they time, come a tick later. If a hit has to land when it did, move its event earlier
in the animation.

**An animation that sets a shape's Disabled**, its place or size, an area's Monitoring or a field of your simulated node now does so
in the match too. Take out the code that made up for it, and give `RESET` the same tracks.
:::

:::unreal
**Two transitions of one Priority Order** whose rules are both true are now taken in the order Unreal takes them. To choose
yourself, give the one you want the lower **Priority Order**.

**An animation's curves on the mesh** (a morph target, a material) now go through your AnimGraph's blends, where two layers with
the same curve added up. Take out what made up for it.

**A state that `Play` or `CrossFade` starts** now runs its **Entered State Event**, and the one it leaves its **Left State
Event**. Take out what made up for it.

**A state machine whose pose fades out** now goes on changing states until it's gone, as in Unreal, and its notifies fire. To
keep a transition from that, turn on its **Only Evaluate When Active**.

**A state machine that begins again** now goes through its first states at once, as in Unreal: back from a jump into Idle, Walk
and Run, it used to blend from Walk to Run. The states it passes tell of it too. For a blend, turn off the machine's
**Skip First Update Transition**.
:::

:::web
**A state that `play` or `crossFade` starts** now shows its first frame for a tick before it moves on, so its events, and the
hits they time, come a tick later. If a hit has to land when it did, move its event earlier in the clip.
:::

## From 0.59 and older

**Animations look smoother, and show up to a tick later**: a character's bones now move between ticks, in step with its body.

:::unity
**A clip that swaps sprites or changes colours, materials, lights or blend shapes** now shows it on every machine. Take out
the second `Animator` or the script that played them.
:::

:::godot godot-csharp
**What an animation does to looks** (a sprite's frame, a colour, a light, a blend shape) now shows on every machine. Take out the
second `AnimationPlayer` or the script that played it.

**A blend space's animations** now go on as its **Sync Mode** says, as in Godot, where the match always kept them in step. To
keep that, set Sync Mode to **Cyclic Mutable**. In Godot 4.5 and 4.6, turn **Sync** on and make the animations the same length.
**Blend Mode** now counts too.

**An `AnimationTree`'s saved parameters** (a blend position, a condition) are now what the match starts with, where it started
with 0 and off. Set them in the Inspector to what your game begins with.
:::

:::web
**`new Bullet(...)` and `Bullet.spawn({ ... })`** now create the whole entity when a `defineEntity` has the class, with its body,
its colliders and its other classes, where they created an object without them before. If two or more have it, both are an
error: spawn the one you mean, like `BulletEntity.spawn({ ... })`. To keep an object without a body, give it an entity of its
own, `export const Ghost = defineEntity({ bullet: Bullet })`, and call `Ghost.spawn({ ... })`.

**A `rotation` given to the `spawn` of an entity with a 2D body** now turns it. Before, it did nothing.
:::

## From 0.58 and older

Players now hear each other's inputs a little before the tick they're for. A changed client could see an input early and
answer it. Turn **Early Inputs** off in [the game's settings](settings.md) where that would be unfair, such as in a game
decided by what two players do in the same tick.

:::unity godot-csharp
**In a game with [`shards`](settings.md)**, `[Local]` methods and `PurrEvents.Subscribe` now hear every event sent to the
match, from any region, where only the players near that region heard it before. If one should stay with the players nearby,
send it to an object there instead, or check the distance in the handler. What reaches whom, and what it costs, is in
[Events](events.md#in-a-world-split-between-servers).
:::

:::unity godot godot-csharp unreal
**An object under one that isn't simulated** now has its local place on that one, as in your engine, not the world's: take out what your code did to make up for it.
:::

:::unity
**Two Physics Materials** now mix as their **Friction Combine** and **Bounce Combine** say, as in Unity, in 3D and 2D. In 3D
that's the average of the two unless you set it, so bodies slide a little differently, and a ball bounces half as much off a
floor with no material. Set the ball's Bounce Combine to **Maximum** for the bounce it had. A match saved or recorded before
the update goes on by the old rule.

**Linear and Angular Damping** now slow a body as much as in Unity, where they slowed it less before. If you raised them to
make up for that, lower them again.

**A body spins as fast as your project lets it**, as in Unity: in 3D the **Default Max Angular Speed** (Project Settings >
Physics), in 2D the **Max Rotation Speed** (Project Settings > Physics 2D). Before, each could turn 45 degrees a tick, whatever
those said. Many an older project has 7 radians a second there, about one turn, so its fast bodies now spin slower. Raise it for
all of them, or for one with `rb.maxAngularVelocity = 50;` in simulated code. Where the project's limit is high, as a new
one's is, a body may now turn up to 90 degrees a tick.

**A kinematic body moved with `MovePosition` or `MoveRotation`** now says how fast it goes (`linearVelocity`,
`angularVelocity`), as in Unity. Set `isKinematic = false` and it flies on at that speed, where it stopped before. To let it
go at rest, set both to zero there too.

**Root motion of an object under a scaled one** now goes as far as in Unity. A body's left out the scale of what is above it.

**A 2D collider of several shapes** (a `PolygonCollider2D` that isn't convex, an `EdgeCollider2D` of several segments, a
tilemap's, a composite) now sends one Enter and one Exit, and one Stay a step, as in Unity, where each of its shapes sent its
own before. Code that worked around that, such as a count of the shapes touched, can go.

**A 2D cast** (`Collider2D.Cast`, `Rigidbody2D.Cast`, `BoxCast`, `CircleCast`, `CapsuleCast` and their All forms) from where a
body rests now goes along the floor and meets the wall ahead, as in Unity, where a box met the floor at a `distance` of 0
before. Where a cast starts in a collider, its `normal` is now the way out of it, as in Unity. Code that skipped the floor's
hit can go.

**A `PurrRigidbody` or `PurrRigidbody2D` under another object** now goes along where your code moves, turns or scales that
object, as in Unity, where it stayed behind before. Code that moved those bodies as well can go. To leave one behind, take it
out first with `SetParent(null)`.

**A `CharacterController`'s Material** now counts for what touches it, as in Unity, where it had a friction of 0.6 and no bounce.

**More project settings** now count where you changed them: Physics' **Sleep Threshold**, and Physics 2D's **Linear Sleep
Tolerance** and **Max Translation Speed**.

**An Animator now starts in its default state**, as in Unity, where it followed an **Entry** transition whose conditions held at
the start. Entry transitions still count each time the state machine is entered later. From Unity 6.4 the controller's
**Evaluate Transitions On Start** decides.

**Humanoid animation**: a state's **Foot IK** now counts, and a layer whose Avatar Mask has the root off leaves the hips to the
layer under it, both as in Unity.

**The build now warns of every physics and animator setting you changed that does nothing in the match**, such as **Exclude
Layers** or **IK Pass**. Nothing plays differently.
:::

:::godot godot-csharp
**Two bodies that touch** now mix their materials as in Godot: the lower **Friction** counts, their **Bounce** adds up, and
**Rough** and **Absorbent** work. A 3D body with no material has a friction of 1, where it had 0.6. So bodies slide and bounce
differently: set the Friction and Bounce you want on both. A match saved or recorded before the update goes on by the old
rule.

**A body or area of several collision shapes** is now told once that another body came and once that it left, as in Godot,
where it was told for each pair of their shapes before. Code that counted them can go. A `TileMapLayer` is told of once too,
where one whose TileSet has two physics layers was two bodies.

**`test_move` and `move_and_collide(motion, true)`** of a `RigidBody2D` along a floor made of several bodies now go on to the
wall, as in Godot, where the next body of the floor stopped them before.

**Constant Linear** and **Constant Angular Velocity** of a static or animatable body, and a tile's **Linear Velocity**, now work:
what's on it is carried, as in Godot. If your code pushed what's on a belt to make up for it, take that out, or it goes twice
as fast.

**A `Skeleton3D`'s Motion Scale**, a bone that's off and **Show Rest Only** now count in the match, as in Godot. A hitbox on a
bone goes where you see the bone, and root motion goes as far.

**A `TileMapLayer` that's off** no longer has a body in the match.

**The project's sleep speed**, and with Jolt Physics its **Allow Sleep**, **Bounce Velocity Threshold** and **World Node**, now count.
With World Node set to **Node B**, a joint to the world has its limits the other way around than before, as in Godot.

**The build now warns of every setting you changed that does nothing in the match** (PGD0092), such as **Collision Priority**,
and of an animation that sets one, such as a hitbox's `disabled`. Nothing plays differently.
:::

:::unreal
**Two Physical Materials** now mix as their **Combine Modes** say, as in Unreal. That's the average of the two unless you set
it, so bodies slide a little differently, and a ball bounces less off a floor of the default material. Set the ball's
Restitution Combine Mode to **Max** for the bounce it had. A match saved or recorded before the update goes on by the old rule.

**Kill Z** (World Settings) now works: an Actor that physics or its character movement takes below it is destroyed, as in
Unreal, where it fell on before. A level that doesn't set it has Unreal's own, 10 km down. Untick **Enable World Bounds
Checks** to let things fall on.

**Generate Overlap Events** now counts, as in Unreal: a trigger hears a component only where both have it on. A Skeletal Mesh
has it off by default, so hit bones that came into a trigger before no longer do until you turn it on. The build warns of a
trigger and of hit bones that nothing is told of.

**Which notifies the match hears** is now what the animation says, as in Unreal:

- Of a blend space, those of the animation that shows most. Set its **Notify Trigger Mode** to **All Animations** to hear
  the others.
- Of an evaluator, none while its **Teleport to Explicit Time** is on, as it is by default. Turn it off to hear those on the way.
- A notify's **Trigger Weight Threshold** and **Trigger on Follower** count.

**A transition from a state to itself** is taken where its **Allow Inertialization for Self Transitions** is on. And root motion
that turns an Actor turns it all the way while its animation blends in, as in Unreal.

**A Landscape with a Collision Mip Level above 0** has its ground exactly where Unreal has it. And hit bones keep their size
where **Skip Scale from Animation** is on, or where the mesh is scaled differently along its axes.

**A constraint's Angular Rotation Offset and Scale Linear Limits** now count, as in Unreal. So do a collision shape's own
**Collision Enabled** and **Contribute to Mass**. A linear limit with **Soft Constraint** on and no stiffness or damping holds
nothing. Untick Soft Constraint to keep the limit.

**The build now warns of every setting you changed that does nothing in the match**, such as a component's **Inertia Tensor
Scale**. Nothing plays differently.
:::

:::web
**A `TilemapCollider` or a `ChainCollider`** is now one collider to what touches it, and to `raycastAll` and `castAll`, where
each of its shapes was met by itself before. Code that worked around that, such as a count of the tiles touched, can go.

**`Physics2D.sweep`** along a floor made of several bodies no longer meets the next one of them as a wall, and neither does a
`Physics2D.cast` with a `skin`.
:::

:::godot
**A node's `rotation`** read in simulated code is now the angles your code set, as in Godot, until something else turns the
node. Before, it was worked out from how the node is turned, so `rotation.x` stayed within 90 degrees and the others within
180. If your code counts on that, wrap the angle where you read it: `wrapf(rotation.y, -PI, PI)`.
:::

:::godot-csharp
**A node's `Rotation`** read in simulated code is now the angles your code set, as in Godot, until something else turns the
node. Before, it was worked out from how the node is turned, so `Rotation.X` stayed within 90 degrees and the others within
180. If your code counts on that, wrap the angle where you read it: `Mathf.Wrap(Rotation.Y, -Mathf.Pi, Mathf.Pi)`.
:::

:::unreal
**A body your code moves** and then lets go with `SetSimulatePhysics(true)` now flies on at the speed it was moved at, as in
Unreal, where it stopped before. To let it go at rest, call `SetPhysicsLinearVelocity(FVector::ZeroVector)` there too.

**A body spins as fast as the project's Max Angular Velocity lets it** (Project Settings > Physics, 3600 degrees a second in a new
project), as in Unreal, where each could turn 45 degrees a tick before, 2700 a second at 60 ticks. To hold one to less, tick
**Max Angular Velocity** on its Purr Body and give it a number.

**`ON(Touched)`, `ON(Parted)` and `ON(Hit)`** now come once for each other Actor, however many components of the two touch,
where they came for each pair of components before.

**Linear and Angular Damping** now slow a body as much as in Unreal, where they slowed it less before. With a Linear Damping
of 6, a body that's thrown goes 10% less far and one that falls ends 10% slower. If you raised them to make up for that,
lower them again. With Unreal's default damping there's next to no difference.
:::

:::godot godot-csharp
**`apply_impulse` and `apply_force`** (`ApplyImpulse`, `ApplyForce`) now turn a body whose shapes aren't centered on it, as in
Godot, with no position given too. To push it without turning it, use `apply_central_impulse` or `apply_central_force`.

**With Jolt Physics, a `RigidBody3D` spins as fast as the project's Max Angular Velocity lets it** (Project Settings > Physics >
Jolt Physics 3D > Limits), as in Godot, where each could turn 45 degrees a tick before. At 60 ticks a second and Godot's default
of 2700 degrees that is the same.

**A frozen `RigidBody2D` whose Freeze Mode is Kinematic**, moved by its position, now goes there over the step and pushes
what is in its way, as in Godot and as in 3D.

**Linear and Angular Damp** now slow a body as much as in Godot. With a Linear Damp of 6, a body that's kicked goes 10% less
far than before, and one a steady force pushes goes 4% faster. With Godot's default damp there's next to no difference.
:::

:::unity
**A player in a `.purr` file's component, event or struct** is a `PlayerID` in C#, where it was a `uint`.
:::

:::godot-csharp
**`PurrEvents.Subscribe`** now hears every one of the event sent in the match, as in Unity, where it heard only those sent to
no node. For one node's, use `node.Subscribe<T>`.
:::

A program of your own in C that runs matches with `purr/session.h` sends packets where it sent local data. Each packet has a
type, a number you choose:

| Before | Now |
|---|---|
| `purr_session_listen_data(s, receive, user)` | `purr_session_hear_packets(s, &type, 1, receive, user)`. `receive` is given the packet's type in place of the sender's connection |
| `purr_session_send_data(s, data, size)` | `purr_session_send_packet(s, type, NULL, 0, data, size)`, which returns `PURR_PACKET_SENT` or why it wasn't sent |
| `purr_session_data_generation(s)` | `purr_session_generation(s)` |

:::godot godot-csharp
## From 0.56 and older
:::

:::godot
What a function is for is written above it now, in a comment that starts with `#@`, where it was a call in `_ready`:

```gdscript godot fragment
# Before
func _ready() -> void:
    Simulated.on(tick, _move)
    Simulated.on(damaged, _on_damaged)
    Simulated.command(buy).with_ownership()

# After
#@simulate
func _move(delta: float) -> void:

#@on(damaged)
func _on_damaged(amount: int) -> void:

#@command @with_ownership
func buy(item: int) -> void:
```

- **Write new scripts with these [attributes](scripts.md#attributes).** The old calls are obsolete. They still work, and each
  one is a warning (`PGD0133`) that gives the new line and where it goes.
- **To change them all at once**, open **Project > Tools > Cheetah: Update Scripts**. It moves every call of the project's
  scripts to its function or field and leaves the rest of the file as it is. Commit your project first, so you can look
  through what it changed.
- **Godot 4.5** is the oldest version the addon runs on.
- **Godot's `unused_signal` warning** is turned off in the project's settings, once. A signal that is heard by a `#@on(...)` and
  emitted by another script looks unused to Godot. Turn it back on in **Project Settings > Debug > GDScript** if you want it.
:::

:::godot-csharp
**Godot 4.5** is the oldest version the addon runs on.
:::

## From 0.55 and older

A match no longer starts by itself as a level loads: it starts when
[something starts it](network.md#what-starts-a-match), the start flags or your code. With no flag set and no call to
`Session`, pressing Play starts no match and spawns no player.

:::unity
- **A scene with no runner** used to play alone. Add **GameObject > PurrNet Cheetah > Runner**, whose start flags start a
  match when you press Play, or call `Session.Start()`.
- **A runner with both start flags on None** used to play alone too. Now it waits for your code: `Session.Start()`,
  `Session.Open()` or a join. `Session.Open()` with no match starts one, so a menu needs no `Session.Start()` before it.
- **A menu's Play button** that only loads a level now calls `Session.Start()` first
  ([A menu before the match](scenes.md#a-menu-before-the-match)).
- **Tests** that make a `PurrRunner` call `Session.Start()` after it.
- **Hosting Mode** has two more choices, **Dedicated Server** and **Single Player**. A game that always calls
  `Session.Connect` to reach your server keeps working as it is; with **Dedicated Server** the start flags also run your
  server and join it as you press Play.
- **With Lion's `NetworkManager`**, its own start flags decide, as before. `StartServer` with no client now runs the match
  with no player of that machine's in it. For a host who plays, call `StartHost`.
:::

:::godot godot-csharp
- **The main scene** used to play alone. The start flags in **Project Settings > Cheetah > Testing** start a match now, on by
  default: a game you run from the editor meets the others in this computer's test room.
- **A game whose menu decides** clears the flags and calls `Session`'s start, open or a join. In no match, open starts one.
- **Leaving a match** used to start one of this machine's own, and now leaves you in none. Where the game should go on alone,
  call start after it.
- **A test run with `--script`** calls `Session.start()` itself.
- **Hosting Mode** has two more choices, **Dedicated Server** and **Single Player**.
:::

:::web
- **`Simulation.load`** used to start a match of the page's own. Add `start: true` to its options to keep that, or let your menu
  call `Session.start()`, `Session.open()` or `Session.join(code)`. In no match, `Session.open()` starts one.
- **`hosting`** has two more choices, `"dedicated-server"` and `"single-player"`.
:::

:::unreal
- **A level** used to play alone. The start flags in **Project Settings > Plugins > PurrNet Cheetah > Testing** start a match
  now, on by default: Play and a Standalone Game meet in this computer's test room.
- **A game whose menu decides** clears the flags and calls `Start` of **Purr Match**, **Open Match** or **Join Match**. In no
  match, **Open Match** starts one.
- **A menu's Play button** that only opens a level now starts a match first
  ([A menu before the match](scenes.md#a-menu-before-the-match)).
- **Hosting Mode** has two more choices, **Dedicated Server** and **Single Player**.
:::

:::unity godot godot-csharp web
## From PurrNet Simulation (0.15 and older)
:::

:::unity
The package was called `dev.purrnet.simulation` and its C# namespace `PurrNet.Simulation`. Your scenes and prefabs keep
working as they are; the names change by hand, once. Close Unity, and in the project's folder:

1. In `Packages/manifest.json`, replace the `dev.purrnet.simulation` line with
   `"dev.purrnet.cheetah": "https://github.com/PurrNet/Cheetah-Unity.git"`.
2. Delete the folder `Packages/dev.purrnet.simulation.generated`. Left there, it stops the project from compiling
   (`CS0234: The type or namespace name 'Simulation' does not exist in the namespace 'PurrNet'`).
3. In your scripts, replace `PurrNet.Simulation` with `PurrNet.Cheetah`. An assembly definition that names
   `PurrNet.Simulation.Runtime`, or another of the package's, needs the same.
4. Rename `ProjectSettings/PurrSimulationProject.asset` to `PurrCheetahProject.asset`, and
   `UserSettings/PurrSimulation.asset` to `PurrCheetah.asset`, where they exist. Replace `PurrNet.Simulation` with
   `PurrNet.Cheetah` inside them too.

Then open the project: the editor fetches the new `purr` and writes the new generated folder.
:::

:::godot
Upgrade the addon as above, then rename the `[purr]` section of `project.godot` to `[cheetah]`.
:::

:::godot-csharp
Upgrade the addon as above, then rename the `[purr]` section of `project.godot` to `[cheetah]`, and replace
`PurrNet.Simulation` with `PurrNet.Cheetah` in your C# scripts and the `.csproj`.
:::

:::web
Replace `@purrnet/simulation` with `@purrnet/cheetah` in `package.json` and in your imports, then `npm install`.
:::

:::unity
## When the folder doesn't compile

Unity loads none of your project's scripts while one doesn't compile, and that includes the package's own editor code.
When the editor can't mend the folder by itself, the Console says why, as an error, once:

| It says | What to do |
|---|---|
| `... doesn't compile with dev.purrnet.cheetah 0.1.0 (...), and purr (<its path>, built by <its version>) wrote it again as it was ... this purr and the package don't fit` | The purr the editor uses is not the one built with this package. Name the right one in Project Settings > PurrNet Cheetah (or `PURR_COMMAND`): the folder is written again as soon as it is there |
| `... doesn't compile (...) ... turn on Build while editing ... or run purr unity ...` | Turn on Build while editing in Project Settings > PurrNet Cheetah, or run the command it gives in your project's folder |
| `... doesn't compile (...) ... which purr writes again as soon as it is found. The purr command isn't found ...` | Name purr as the sentence says |
| `<a file> doesn't compile, and it is in Packages/dev.purrnet.cheetah.generated ... but purr didn't write it` | A file of yours is in purr's folder: move it into `Assets`, or delete it |

If you open a project whose folder doesn't compile, nothing of the package can run before Unity has compiled it, so
nothing is said in the Console: Unity's own error names a file in the folder, and that file's first lines say what to
run. Run it in the project's folder, with the purr built from the package's sources:

```
purr unity Assets -o Library/Purr --assets Assets --dev
```

Or delete `Packages/dev.purrnet.cheetah.generated`, where none of your own scripts names your game's types: the
project then compiles without it, and the editor writes it again. Unity's Safe Mode, which the editor offers when a
project doesn't compile, runs no code of your project or its packages, so it can't write the folder either: leave it,
or run the command first.

On a build server, where Unity runs in batch mode, add `-ignoreCompilerErrors` to the game's build: Unity then loads the
package's editor code, which compiles, the build writes the folder again, and the next launch compiles it.

```
Unity -batchmode -nographics -quit -projectPath <project> -ignoreCompilerErrors -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch
```

Without it, Unity stops at the first compile with `Scripts have compiler errors.` and runs nothing of the package.
:::
