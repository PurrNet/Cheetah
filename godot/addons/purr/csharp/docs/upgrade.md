<!-- Written by the framework's docs tool from its shared page upgrade.md: edit that page and write it again, not this file. -->

# Installing and upgrading

The package and the `purr` command go together: `purr` builds your game, and each version of the package fits one
version of it. A released package downloads its own `purr` the first time it's needed, and the build waits for it.
Each version is kept in its own folder under your local application data (`PurrNet/Cheetah/purr/`), so projects on
different versions don't get in each other's way, and a Unity, a Godot and a web project of one version share it.

## Installing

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

## Another purr

A `purr` you built yourself, or a cache of your own on a build server, is named here. It must be the version of the
package, or a development build of it: another one is refused, with both versions.

On a build server, or for one run, name it in the `PURR_COMMAND` environment variable. That comes before the project's own
setting. `PURR_TOOLCHAINS` names the folder downloads are kept in.

The setting is **Editor Settings > Cheetah > Purr Path**.

`purr-cs`, which reads your C#, is found beside `purr` or on `PATH`. Name another in **Editor Settings > Cheetah >
Purr CS Path**, or the `PURR_CS` environment variable.

## What purr writes

The built game is in `.godot/purr`, which Godot's own `.godot` folder holds. Nothing there is yours to edit.

## Upgrading

While a newer release is out, the **Cheetah** panel at the bottom of the editor says so. Press **Update**, then **Restart**.
An addon you keep as a Git clone is left alone.

To do it by hand, close Godot, delete `addons/purr` and `addons/purrnet`, and copy the new ones in their place. Copied over the old ones,
files the new version no longer has stay behind, and a C# project then doesn't compile. Open the project: the addon fetches the new version's
`purr`. (If you set Purr Path or `PURR_COMMAND`, update it to the matching version or clear it so the addon uses its own.)

## From 0.60 and older

**A spinning body whose weight isn't at its middle** now goes as fast as your code says. Its spin gave it another speed in
the tick it was made and, in 3D, when its colliders changed. Take out what made up for it.

**A 2D body whose node you turn off and on** now goes on at the speed it had, as in Godot, and no longer starts still. To stop
it, set its `linear_velocity` and `angular_velocity` (`LinearVelocity` and `AngularVelocity` in C#) to zero.

**A state that `play` or `cross_fade` starts** (`Play` and `CrossFade` in C#) now shows its first frame for a tick before it
moves on, so its events, and the hits they time, come a tick later. If a hit has to land when it did, move its event earlier
in the animation.

**An animation that sets a shape's Disabled**, its place or size, an area's Monitoring or a field of your simulated node now does so
in the match too. Take out the code that made up for it, and give `RESET` the same tracks.

## From 0.59 and older

**Animations look smoother, and show up to a tick later**: a character's bones now move between ticks, in step with its body.

**What an animation does to looks** (a sprite's frame, a colour, a light, a blend shape) now shows on every machine. Take out the
second `AnimationPlayer` or the script that played it.

**A blend space's animations** now go on as its **Sync Mode** says, as in Godot, where the match always kept them in step. To
keep that, set Sync Mode to **Cyclic Mutable**. In Godot 4.5 and 4.6, turn **Sync** on and make the animations the same length.
**Blend Mode** now counts too.

**An `AnimationTree`'s saved parameters** (a blend position, a condition) are now what the match starts with, where it started
with 0 and off. Set them in the Inspector to what your game begins with.

## From 0.58 and older

Players now hear each other's inputs a little before the tick they're for. A changed client could see an input early and
answer it. Turn **Early Inputs** off in [the game's settings](settings.md) where that would be unfair, such as in a game
decided by what two players do in the same tick.

**In a game with [`shards`](settings.md)**, `[Local]` methods and `PurrEvents.Subscribe` now hear every event sent to the
match, from any region, where only the players near that region heard it before. If one should stay with the players nearby,
send it to an object there instead, or check the distance in the handler. What reaches whom, and what it costs, is in
[Events](events.md#in-a-world-split-between-servers).

**An object under one that isn't simulated** now has its local place on that one, as in your engine, not the world's: take out what your code did to make up for it.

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

**A node's `Rotation`** read in simulated code is now the angles your code set, as in Godot, until something else turns the
node. Before, it was worked out from how the node is turned, so `Rotation.X` stayed within 90 degrees and the others within
180. If your code counts on that, wrap the angle where you read it: `Mathf.Wrap(Rotation.Y, -Mathf.Pi, Mathf.Pi)`.

**`apply_impulse` and `apply_force`** (`ApplyImpulse`, `ApplyForce`) now turn a body whose shapes aren't centered on it, as in
Godot, with no position given too. To push it without turning it, use `apply_central_impulse` or `apply_central_force`.

**With Jolt Physics, a `RigidBody3D` spins as fast as the project's Max Angular Velocity lets it** (Project Settings > Physics >
Jolt Physics 3D > Limits), as in Godot, where each could turn 45 degrees a tick before. At 60 ticks a second and Godot's default
of 2700 degrees that is the same.

**A frozen `RigidBody2D` whose Freeze Mode is Kinematic**, moved by its position, now goes there over the step and pushes
what is in its way, as in Godot and as in 3D.

**Linear and Angular Damp** now slow a body as much as in Godot. With a Linear Damp of 6, a body that's kicked goes 10% less
far than before, and one a steady force pushes goes 4% faster. With Godot's default damp there's next to no difference.

**`PurrEvents.Subscribe`** now hears every one of the event sent in the match, as in Unity, where it heard only those sent to
no node. For one node's, use `node.Subscribe<T>`.

A program of your own in C that runs matches with `purr/session.h` sends packets where it sent local data. Each packet has a
type, a number you choose:

| Before | Now |
|---|---|
| `purr_session_listen_data(s, receive, user)` | `purr_session_hear_packets(s, &type, 1, receive, user)`. `receive` is given the packet's type in place of the sender's connection |
| `purr_session_send_data(s, data, size)` | `purr_session_send_packet(s, type, NULL, 0, data, size)`, which returns `PURR_PACKET_SENT` or why it wasn't sent |
| `purr_session_data_generation(s)` | `purr_session_generation(s)` |

## From 0.56 and older

**Godot 4.5** is the oldest version the addon runs on.

## From 0.55 and older

A match no longer starts by itself as a level loads: it starts when
[something starts it](network.md#what-starts-a-match), the start flags or your code. With no flag set and no call to
`Session`, pressing Play starts no match and spawns no player.

- **The main scene** used to play alone. The start flags in **Project Settings > Cheetah > Testing** start a match now, on by
  default: a game you run from the editor meets the others in this computer's test room.
- **A game whose menu decides** clears the flags and calls `Session`'s start, open or a join. In no match, open starts one.
- **Leaving a match** used to start one of this machine's own, and now leaves you in none. Where the game should go on alone,
  call start after it.
- **A test run with `--script`** calls `Session.start()` itself.
- **Hosting Mode** has two more choices, **Dedicated Server** and **Single Player**.

## From PurrNet Simulation (0.15 and older)

Upgrade the addon as above, then rename the `[purr]` section of `project.godot` to `[cheetah]`, and replace
`PurrNet.Simulation` with `PurrNet.Cheetah` in your C# scripts and the `.csproj`.
