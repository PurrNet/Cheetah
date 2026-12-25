<!-- Written by the framework's docs tool from its shared page porting.md: edit that page and write it again, not this file. -->

# Making your scripts simulated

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
