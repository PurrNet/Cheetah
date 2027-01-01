---
title: Making your scripts simulated
features: [editor-integration]
engines: [unity, godot, godot-csharp, web]
---

:::unity
A script becomes part of the match when its class derives from `SimulatedIdentity` instead of `MonoBehaviour`.
Changing that one word by hand is enough to start, and what the simulation then asks of the script is mostly
mechanical: a mark on each of Unity's messages, `partial` on a class with lines that only show things, a button's
method made a command. **Make Simulated** does those for you, shows you every change before it writes anything,
and lists what it left for you with the simulation's own words.

## Doing it

In the Unity editor, choose the scripts and ask for it in either of two places:

- **Project window**: select scripts or folders, then right-click > **PurrNet Cheetah > Make Simulated...**
  (also in the **Assets** menu).
- **Inspector**: a component's ⋮ menu > **Make Simulated...**, for that component's script.

A window opens with what would change. **Nothing is written until you press Apply.** Then the scripts are written,
Unity compiles them as after any edit, and the Console says what was written. A script you changed in the meantime
is not written, and the window says so: press **Port Again** to see it as it is now.

The same from a terminal, at the project's folder, with the project opened in Unity at least once (the porter
compiles your scripts as Unity's last compile did, with its references and defines):

```
purr port Assets/Scripts/Player.cs        # shows the changes, writes nothing
purr port Assets/Scripts                  # every script in the folder and under it
purr port --write Assets/Scripts          # writes them
```

`purr port` ends with 0 when there is nothing to do, 3 when it ported everything with nothing left for you, 4 when
something is left for you, 1 when it failed or a file changed on disk wasn't written, and 2 for a mistake in the
command. `--json` gives the same as data.

## What it does

Each step, in the order it runs:

1. **Which classes.** Each `MonoBehaviour` of the scripts you chose, with the classes it derives from and the ones that
   derive from it in your project (a class line is simulated as a whole): `MonoBehaviour` becomes `SimulatedIdentity`
   and `using PurrNet.Cheetah;` is added. A script brought in because of the line is listed with why.
2. **Marks and names.** Each of Unity's six lifecycle messages gets the simulation's mark and a non-Unity name so Unity
   doesn't call it on its own (`Update` becomes `[Simulate] void OnTick()`, `Awake` becomes `[On<Events.EarlySpawned>] void OnEarlySpawned()`,
   `OnEnable` becomes `[On<Events.Enabled>] void OnEnabled()`, `Start` becomes `[On<Events.Spawned>] void OnSpawned()`,
   `OnDisable` becomes `[On<Events.Disabled>] void OnDisabled()`, `OnDestroy` becomes `[On<Events.Destroyed>] void OnDestroyed()`).
   `FixedUpdate`, `LateUpdate` and the collision and trigger messages keep Unity's names and are marked
   (`[Simulate] void LateUpdate()`), and so does an `Update` in a class with either of the first two, or in a game with
   a `LateUpdate`: the line says why. One is left plain C#: the `Update` of a class there is one of for the whole match (it keeps `Instance =
   this;`), where all it changes is by calling the class's own methods when a key or a mouse button goes down
   (`if (Input.GetMouseButtonDown(0)) TryBuildAt(hit.point);`). Marked, it would read the devices of the player who
   owns the object, and no player owns an object that is the whole match's: every machine would follow the host's
   clicks. Left plain, each player's machine reads its own, and the methods it calls become commands in step 4,
   handed what the click gave. **This changes who runs the code**, and is listed under "Check who runs these now". Where
   one of those commands can't be made, `Update` is marked as any, and the window says why.
3. **`partial`**, on a class with a View (step 7) or a raise of an event: each runs as plain C# in a part of the class
   made for you, which needs the class to be `partial`.
4. **Commands.** A method that changes the match's state and that nothing in the match calls (a button's, or a
   UnityEvent's, or the plain `Update` of step 2) becomes a `[Command]`, sent to the server and run there for the
   player who pressed it. **This
   changes who runs the code**, so the window lists each one apart, under "Check who runs these now", with who calls it.
   A value it returned that no script reads is dropped (a command returns nothing: the server runs it later); where a
   script reads it, it is not made a command, and the window names the script.
5. **Commands for the scripts it leaves alone.** Where a script it leaves alone (a camera's, a HUD's) calls a method of
   the match's that the match calls too (`unit.SetSelected(true)`), a `[Command] RequestSetSelected` that calls it is
   put beside the method, and the script calls that instead. Its file is changed by that one call, and listed under
   "Check who runs these now".
6. **The fixes that keep what the script means**, such as a data struct's field made public, or a value a line that
   only shows reads worked out on the line before.
7. **Views.** The lines of a simulated method that only show things (they reach Unity's objects: an animator, a
   sound, a UI panel, particles) are wrapped where they stand in `View(() => ...)`, neighbours in one block in one
   View, and the window names each (see [What only this machine shows](views.md)). Where the lines set what
   the class's fields decide, or run every tick, it says a `[View]` method shows that every frame, right on a
   machine that joins later too. A raise of an event is left as you wrote it.
8. Steps 2 to 7 again, until nothing more changes.

A script keeps its file, its `.meta`, its comments, blank lines, line endings and encoding: each change is the line
the window shows, and nothing else of the file moves.

## What it leaves alone

- A `ScriptableObject`, a plain class, and a script in an `Editor` folder: they aren't part of a scene.
- Found in a folder (not chosen by name), a script that shows things on your machine: one that draws with `OnGUI`,
  holds a camera, a canvas, a `RectTransform` or a type of Unity's UI, UI Toolkit, EventSystems or TextMesh Pro, or
  a camera's follow (it runs in `LateUpdate`, with `Start` or `Awake` at most besides, and changes nothing but its own
  fields and where a Transform is). It stays a `MonoBehaviour` and reads the match. Choose it by name to port it
  anyway. One that the match's scripts read (`GameManager.Instance.IsGameOver`) or keep in a field is ported all the
  same, as the match can read only what it simulates, and the window says which script uses it; so is one whose own
  code changes the match (`Money -= cost;`, of a static the match keeps), as only the match's code can, and the
  window says the line.
- A script Unity hasn't compiled yet (added since its last compile): let Unity compile, then ask again.
- A script that is simulated already: nothing to change.

## What it leaves for you, and why

The window lists, with the line and the simulation's words:

- **What the simulation still refuses.** Each says what to write instead. The porter never guesses: a rewrite it isn't
  sure keeps what the script does is left for you.
- **Fixes offered, not applied.** Your IDE offers the same quick fixes; each of these may change what the script
  does, which is why it's yours to choose: `localPosition` for `position`, a field marked `[Local]` (kept on this
  machine, out of the match), a value's last tick read with `.Previous()`, and so on.
- **C#'s own errors**, when the scripts don't compile as they are: the simulation's checks need code that compiles.

## Prefabs, scenes and the Inspector

Each component keeps its script, as prefabs and scenes name a script by its `.meta`, which the porter never touches.
The values the Inspector gave each component, on a prefab and as a scene's override, are the match's when it starts:
the porter changes no field's name or type. A field the simulation refuses (one whose type the match can't hold) is
listed in the window with what to write instead; until you change it, its value stays in the prefab and the scene as
Unity saved it.

Nothing is sent anywhere: the porter runs on your machine, on your project's files.
:::

:::godot godot-csharp
You have a game in Godot's own way, or a script written as Godot's docs have it, and want it in the match. Most of the
script stays as it is: the same `position`, `velocity`, `move_and_slide()`, `Input` and signals. What changes is which code runs
in the match, and which only shows it on this machine.
:::

:::godot
**Make Simulated** makes most of those changes for you. It shows every change before it writes anything, and lists what it
left for you.

## Make Simulated

Ask for it in any of these places:

- **FileSystem dock**: select scripts or folders, then right-click > **Make Simulated...**
- **Script editor**: right-click a script in the list > **Make Simulated...**
- **Project > Tools > Cheetah: Make Simulated...**: the selected scripts, or the one that is open.

A window opens with what would change. **Nothing is written until you press Apply.** A script you changed in the meantime
isn't written, and a message says so. Press **Port Again** to read the scripts again.

From a terminal, in the project's folder:

```
godot --headless --script res://addons/purr/build/port.gd -- player.gd          # shows the changes, writes nothing
godot --headless --script res://addons/purr/build/port.gd -- enemies            # every script in the folder and under it
godot --headless --script res://addons/purr/build/port.gd -- --write enemies    # writes them
```

It ends with 0 when there is nothing to do, 3 when it ported everything, 4 when something is left for you, 1 when a
script couldn't be written, and 2 for a mistake in the command. `--json` gives the same as data.

This script of Godot's own:

```gdscript godot fragment
class_name Runner
extends CharacterBody3D

@export var speed = 5.0
var coins = 0
var _boost = 0.0
@onready var label = $Label3D


func _physics_process(delta):
	var input = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	_boost = maxf(0.0, _boost - delta)
	velocity.x = input.x * (speed + _boost)
	velocity.z = input.y * (speed + _boost)
	move_and_slide()


func collect():
	coins += 1
	_boost = 2.0
	label.text = str(coins)
```

becomes this one:

```gdscript godot
class_name Runner
extends SimulatedCharacterBody3D

@export var speed := 5.0
var coins := 0
var boost := 0.0
@onready var _label = $Label3D


#@simulate
func _tick(delta: float):
	var input = Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	boost = maxf(0.0, boost - delta)
	velocity.x = input.x * (speed + boost)
	velocity.z = input.y * (speed + boost)
	move_and_slide()


func collect():
	coins += 1
	boost = 2.0
	Simulated.view(func(): _label.text = str(coins))
```

### What it does

- **The class.** `extends CharacterBody3D` becomes `extends SimulatedCharacterBody3D`, and so on
  ([Which class to extend](scripts.md#which-class-to-extend)). Scripts that extend one another are changed together.
- **Ticks.** `_physics_process` becomes a function the match runs every tick, marked `#@simulate`. So does a `_process` that changes the match.
  One that only shows things stays.
- **The start.** The lines of `_ready` that set the match's fields move to a function that runs as the node comes into the
  match, marked `#@on(spawned)`. The rest of `_ready` stays on this machine.
- **Signals.** `body_entered.connect(...)` becomes `#@on(body_entered)` above its function, or `#@on(body_entered) @local`
  where the function only shows things. The same goes for the script's own signals.
- **Names.** A leading `_` means this machine's. A field or function the match uses loses it, and a node of the scene
  (`@onready var label`) gets one. A name that a text, a scene or another script uses keeps its spelling, and you're told.
- **What only shows** goes in a `Simulated.view(func(): ...)`, neighbors in one.
- **Types**, where the value or every call says which: `var hp = 3` becomes `var hp := 3`. A spawned scene gets its class.

A script on a node that shows things stays plain: a `Control`, a `Camera3D`, a `CanvasLayer`. When you choose a folder,
so does a `Node3D` or `Node2D` that holds a camera. Choose that script by name to port it anyway.

### What it leaves for you

It never guesses. What has no certain fix is listed at its line, in the build's words. A script with something left isn't
wrong, only unfinished: the **Cheetah** panel lists the same lines until they're done.

An exported field that holds a sound, a label or another thing the match can't have needs a `_` in its name. That changes
the name the scene saved it under, so rename it yourself and set it again in the Inspector.
:::

:::godot-csharp
Make Simulated reads GDScript only. In C#, change the class, mark its methods, and let the build's errors lead you: each
says what to write, and your IDE offers the fix for many.

This script of Godot's own:

```csharp godot-csharp fragment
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

```csharp godot-csharp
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
:::

:::godot godot-csharp
## Where to start

1. **Decide what the match is.** Players, enemies, shots, doors, pickups, the score and the round's clock are the match's.
   The HUD, menus, cameras, sounds and particles are this machine's, and their scripts stay plain.
2. **Begin with one script**, the player's. Port it, press Play, then take the next. A project where only some scripts are
   simulated plays, and what isn't simulated yet runs on each machine alone. Physics bodies are the match's from the
   start, so a script that isn't ported yet can't move its body. The build warns of those it finds.
3. **Port together what changes one another.** A coin that adds to a player's score, and the player, are both the match's.
4. **Take out the networking you had.** The match sends itself.

## What each thing becomes
:::

:::godot
| In Godot | In the match |
|---|---|
| `_physics_process(delta)` | A function marked `#@simulate` ([Every tick](scripts.md#every-tick)) |
| `_integrate_forces(state)` | The same, with `apply_central_force()` and the rest called on the body itself. Godot never calls this one here |
| `_process(delta)` that shows things | Stays. It reads the match, and changes nothing of it |
| `_ready()` that sets the match's fields | A function marked `#@on(spawned)` ([When it is made](scripts.md#when-it-is-made-and-destroyed)) |
| `_input(event)`, `_unhandled_input(event)` | Read `Input` in a tick. For mouse look, see [Input](input.md) |
| `body_entered.connect(_hit)` | `#@on(body_entered)` above `_hit`. A signal connected in the editor's Node dock: disconnect it there |
| `$HitBox.body_entered.connect(...)` | A script that extends `SimulatedArea3D` on `HitBox`, which calls its parent's |
| `scene.instantiate()` | `scene.instantiate() as Enemy` ([Spawning](spawning.md)) |
| `$Door`, `get_node("../Door")` | The same ([A node by its path](spawning.md#a-node-by-its-path)) |
| `get_node("/root/Main/Door")`, or a path from a node that code made to one of the scene | `get_tree().current_scene.get_node("Door")` |
| `get_tree().get_nodes_in_group("enemies")` | `Simulated.find_all(Enemy)` |
| `await get_tree().create_timer(1.0).timeout` | The same, in the match's time |
| A `Timer` node | A field counted down in a tick, or the `await` above |
| A tween or an `AnimationPlayer` that shows | In a `Simulated.view(func(): ...)` |
| A tween that moves a platform or a door | Move it in a tick: `position = position.move_toward(target, speed * delta)` |
| `rotation.x += turn` on something that rolls over, `rotation_degrees.y` that counts rounds | The same. The match keeps the angles you set as Godot does, on each node whose code reads them back, which adds 28 bytes to it (8 in 2D). `rotate_object_local(Vector3.RIGHT, turn)` needs none |
| An `AnimationPlayer` the game depends on | [PurrAnimator](animator.md) |
| A `NavigationAgent3D` that leads a body | [PurrNavigationAgent3D](navigation.md#an-agent) |
| `agent.velocity_computed.connect(_go)` | `#@on(agent.velocity_computed)` above `_go`. The same for its other signals |
| A button that changes the match | A [command](commands.md) |
| `visible = false`, to turn an object off | `process_mode`, in the match ([Active](active.md)) |
| A game manager autoload | A simulated node in the main scene. Its `static var`s are one for the whole match |

### If your game used Godot's multiplayer

| In Godot | In the match |
|---|---|
| `MultiplayerSynchronizer` | Nothing. Remove it: every field of a simulated script is the match's |
| `MultiplayerSpawner` | Nothing. A node simulated code adds is on every machine. For players, a [player spawner](spawning.md) |
| `if not is_multiplayer_authority(): return` | Nothing. `Input` in simulated code is the owner's, on every machine |
| `set_multiplayer_authority(id)` | `give_ownership(player)` |
| `multiplayer.get_unique_id()` | `is_owner` in this machine's code, `owner_id` in the match |
| `@rpc` that asks the server | A [command](commands.md) |
| `@rpc` that tells everyone | Nothing. Change the field, and show it from `_process` or an [event](events.md) |
| `ENetMultiplayerPeer`, `multiplayer.peer_connected` | `Session.open()`, `Session.join(code)` and `Simulated.player_joined` ([Network](network.md)) |
| `@rpc` code you haven't moved yet | Keeps working, with a [`CheetahMultiplayerPeer`](godot-multiplayer.md) |
:::

:::godot-csharp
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
:::

:::web
Your page already has its game in classes with an `update(dt)`, called from `requestAnimationFrame`, a Three.js loop or a Phaser
scene. `purr port` makes those classes part of the match. It shows every change before it writes anything, and lists what it
left for you.

## Make your classes simulated

In your project's folder, with `@purrnet/vite` installed:

```
purr port src/player.ts          # shows the changes, writes nothing
purr port src                    # every class in the folder and under it
purr port --write src            # writes them
```

It ends with 0 when there is nothing to do, 3 when it ported everything, 4 when something is left for you, 1 when a file
couldn't be written, and 2 for a mistake in the command. `--json` gives the same as data.

This class:

```ts web fragment
export class Ship {
    fuel = 100;
    height = 0;
    speed = 0;

    update(dt: number) {
        if (this.fuel > 0) {
            this.fuel -= 10 * dt;
            this.speed += 4 * dt;
        }
        this.speed -= 2 * dt;
        this.height = Math.max(0, this.height + this.speed * dt);
    }
}
```

becomes this one:

```ts web
import { Match, simulate, Simulated } from "@purrnet/cheetah";

export class Ship extends Simulated {
    fuel = 100;
    height = 0;
    speed = 0;

    @simulate update() {
        const dt = Match.deltaTime;
        if (this.fuel > 0) {
            this.fuel -= 10 * dt;
            this.speed += 4 * dt;
        }
        this.speed -= 2 * dt;
        this.height = Math.max(0, this.height + this.speed * dt);
    }
}
```

### What it does

- **The class.** A class with an `update`, `tick` or `fixedUpdate` method extends `Simulated`. Classes that extend one another
  are changed together.
- **The tick.** The method is marked `@simulate`, and `dt` is read from the match. Your page's own call says in what unit: a
  Three.js clock gives seconds, so `dt` is `Match.deltaTime`. Phaser and `requestAnimationFrame` give milliseconds, so it is
  `Match.deltaTime * 1000`. PixiJS's `deltaTime` counts frames, so it is `Match.deltaTime * 60`. Where nothing says which, the
  parameter stays and is listed for you.
- **Names.** `Simulated` has an `alive` already, so your class's own `alive` becomes `isAlive` in the whole project.
- **Types**, where the values say which: `hp: any = 10` becomes `hp: i32 = 10`, and `target!: string` becomes `target?: string`
  where your code asks whether it's `undefined`.
- **Lines that only draw**, like `this.mesh.visible = false`, `this.label.setText("Hit")` or `this.hitSound.play()`. They go in
  `View(() => ...)` where they stand, so they run once for each player ([Views](views.md)). A line that moves, turns or sizes a
  mesh or a sprite stays and is listed for you, as that can be where the thing is in the match. So does a line that changes what
  your simulated code reads, like `if (this.mesh.visible)`.

A file it can't read whole is never changed, and running it again changes nothing.

### Classes that extend a Phaser object

The match can't hold a picture, so `class Buoy extends Phaser.GameObjects.Image` becomes a class of the match, with its picture
in a field called `sprite`:

```ts web fragment
export class Buoy extends Simulated {
    sprite: Phaser.GameObjects.Image | null = null;

    constructor(x: number, y: number) {
        super();
        this.position = new Vec3(x, y, 0);
    }

    @simulate update() {
        this.position = this.position.add(new Vec3(2, 0, 0)); // was this.x += 2
    }
}

/** Makes what shows a Buoy. */
export function buoySprite(scene: Phaser.Scene, buoy: Buoy) {
    buoy.sprite = scene.add.image(0, 0, "buoy");
    return buoy.sprite;
}
```

- **Where it is, its turn and its size** are the match's. **How it looks** stays Phaser's: `this.setTint(0xff0000)` is
  `this.sprite?.setTint(0xff0000)`, in a View. Whether it shows (`this.setVisible(false)`) is a field called `visible`, which a
  `@view` method shows, so a player who joins later sees it too.
- **Show it in your scene**: `sim.models(Buoy, buoy => buoySprite(this, buoy))`.
- **Places stay in pixels** with `purr({ pixels: true })` in `vite.config.ts` ([Count in pixels](physics2d.md#count-in-pixels)).
- **What only one machine has** is listed for you with what to write instead, like the picture's size, the canvas's size, a
  timer of the scene, a tween that moves the object, or a group.

A class that extends a Three.js object stays whole.

### Classes with an Arcade body

A class that moves by its Arcade body, like `this.setVelocityX(120)`, gets a body of the match and a collider. They are in a
`defineEntity` under the class:

```ts web fragment
export class Crab extends Simulated {
    sprite: Phaser.GameObjects.Image | null = null;
    private speed = 120;

    @simulate update(body: Physics2D.Body) {
        body.velocity = new Vec2(this.speed, body.velocity.y); // was this.setVelocityX(this.speed)
    }
}

/** A Crab with its body. */
export const CrabEntity = defineEntity({
    crab: Crab,
    body: new Physics2D.Body({ gravityScale: 0, fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(24, 14), friction: 0 }),
});
```

- **Its constructor stays as it is**, and `new Crab(1200, 60)` in simulated code creates it with its body
  ([A class with a body](spawning.md#a-class-with-a-body)).
- **Only the picture turns**, as in Phaser. `this.rotation += 0.1` is `this.turn += 0.1`, which a `@view` method shows. The body stays
  upright.
- **Boxes bump into each other a little differently** than in Phaser. Play it once.
- **What it bumps into needs a body too.** A class that your scene's `collider` or `overlap` names beside it, like a star to collect,
  gets one the same way, even with no `update`. A tile layer becomes a `Physics2D.TilemapCollider`, and a picture that stays
  Phaser's gets a static `Physics2D.Body`.
- **What touches what** is heard in the class, not in the scene: `@on(Physics2D.Touched)` in place of the function you gave
  `collider` or `overlap` ([Touches](physics2d.md#touches)).
- **What no `collider` of your scene names** goes through each other, as before: the two bodies get a `layer` and a `mask`. Two
  that go through each other don't hear `Physics2D.Touched`. Ask [`Physics2D.overlap`](physics2d.md#queries) instead.
- **`blocked` and `touching`** are not in the match. At the next `update`, `body.velocity.x` is 0 when a wall stopped it.

A class whose body has drag, acceleration or another setting the match's body doesn't have stays whole. The list names its first
such line and what to write instead. Change it and run `purr port` again.

### What stays as it is

- A class whose `update` another class of the match calls, like a player's weapon. The match holds it as a plain class.
- In a folder, a class that shows things: one that holds a camera, a renderer or a part of the page, runs the page's frames, or is
  called `Hud`, `Menu` or the like. Name its file to port it anyway.

### What it leaves for you

- **Your page's calls.** The match runs each tick and creates each object. So take `ship.update(dt)` out of your page, and move
  `new Ship()` into simulated code: `@on(Events.Started) static open() { new Ship(); }` ([Spawning](spawning.md)).
- **Keys.** A class that listens to the keyboard becomes one that extends `Input`, and the tick takes it:
  `@simulate update(keys: Keys)` ([Input](input.md)).
- **What your page handed the tick**, like the car in `coin.update(dt, car)`. Loop over `Car.findAll()` in the tick instead.
- **A method your page calls less often**, like `setInterval(() => snake.tick(), 150)`. The match calls it every tick, so count
  the time in it: `this.waited += Match.deltaTime; if (this.waited < 0.15) return; this.waited -= 0.15;`.
- **A class that stays whole**, like one that extends a Three.js object. Put its game part in a class that extends `Simulated`,
  and give that class a model with `sim.models`.
- **Lines with no certain fix**, in the build's own words.

It also lists lines that count frames, like `this.x += 2` with no `dt`. They run once a tick now, so check how fast they go.
:::

:::web
## What each thing becomes

| In your page | In the match |
|---|---|
| `update(dt)` of a player or an enemy | `@simulate update()`, with `Match.deltaTime` ([Every tick](scripts.md#every-tick)) |
| The `requestAnimationFrame` loop | Stays, and only draws. It reads the match and changes nothing in it |
| `new Enemy()` | The same in simulated code, or `Enemy.spawn({ position })` ([Spawning](spawning.md)) |
| `class Enemy extends Phaser.GameObjects.Sprite` | `class Enemy extends Simulated`, and `sim.models(Enemy, ...)` creates its sprite |
| `this.setVelocity(120, 0)`, with an Arcade body | `body.velocity = new Vec2(120, 0)`, with a `Physics2D.Body` ([2D physics](physics2d.md)) |
| `this.physics.add.overlap(player, coins, ...)` | `@on(Physics2D.Touched)` in the coin's class ([Touches](physics2d.md#touches)) |
| `addEventListener("keydown", ...)` that controls a player | A class that extends `Input` ([Input](input.md)) |
| Places and speeds in pixels, y down | The same, with `purr({ pixels: true })` ([Count in pixels](physics2d.md#count-in-pixels)) |
| `setTimeout(..., 500)` | `await Match.wait(0.5)` in an `async` method ([Waiting](coroutines.md)) |
| `performance.now()`, `Date.now()` | `Match.time`, in seconds |
| `Math.random()` | The same. Every machine gets the same numbers ([Random](random.md)) |
| A button that changes the match | A [command](commands.md) |
| A sound, a particle, a line in the HUD | In a `View(() => ...)` ([Views](views.md)) |
:::
