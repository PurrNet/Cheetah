<!-- Written by the framework's docs tool from its shared page testing.md: edit that page and write it again, not this file. -->

# Testing your game

A test plays the match as a player would: it starts the match, presses keys, lets ticks run and reads what the match
did. The match runs the same way in a test as in Play, so what a test reads is what a player gets.
The web examples use the starter's `Runner`. The other examples play [the arena shooter](shooter.md).

A PlayMode test (Unity Test Framework) loads your scene, starts the match, presses keys and reads what happened.
To check simulated code without opening Unity, see [Running the match without Unity](run-without-unity.md).

A project made from one of Unity's templates has the Test Framework. A minimal one adds it: Window > Package Manager,
**+** > **Install package by name...**, `com.unity.test-framework` (or `"com.unity.test-framework": "1.4.6"` in
`Packages/manifest.json`, the version Unity 6000.0 offers).

## The assemblies

A test assembly can't name the classes of `Assembly-CSharp`, so the game's scripts go in an assembly of their own:
a folder with the scripts and an `.asmdef`.

`Assets/Game/Game.asmdef`:

```json
{
  "name": "Game",
  "references": ["PurrNet.Runtime", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics", "UnityEngine.UI"]
}
```

`Assets/Tests/Tests.asmdef`:

```json
{
  "name": "Tests",
  "references": ["Game", "PurrNet.Runtime", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics", "UnityEngine.UI"],
  "optionalUnityReferences": ["TestAssemblies"]
}
```

For standalone UDP without Unity UI, the same two files can be smaller. Save the first under
`Assets/Game` and the second under `Assets/Tests` alongside the scripts they compile.

```json
{
  "name": "Game",
  "references": ["PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics"]
}
```

```json
{
  "name": "Tests",
  "references": ["Game", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics"],
  "optionalUnityReferences": ["TestAssemblies"]
}
```

If you create the project and scripts together for a batch run, you can avoid first-compile errors for
`[On<T>]`. Before launching Unity, put `-langversion:11` (Unity 6000.5 and newer) or `-langversion:preview` (Unity
6000.4 and older) on its own line in `Assets/csc.rsp` and
beside each game or test `.asmdef` (`Assets/Game/csc.rsp` and `Assets/Tests/csc.rsp` here).
Keep any other compiler options. If the file already sets `-langversion:`, review that setting before changing it.

Otherwise Cheetah adds the option during compilation unless you've chosen a language version.
Unity can print the same CS8652 errors several times before recompiling successfully in the same run.
Check the final result before treating an early `Tundra build failed` as a failed test run.
Unity 2022.3 doesn't recompile in a project's first run: write the files first, or run it a second time.

`PurrNet.Cheetah.Api` is what simulated scripts use; `PurrNet.Cheetah.Runtime` has the `PurrRunner`, which a
test starts the match with, and which a plain script of the game reads too (`PurrRunner.current.room`, a menu's room
code). Standalone projects get `PlayerID` from `PurrNet.Cheetah.Runtime`. You can omit `PurrNet.Runtime` from
both lists, but scripts that name `PlayerID` still need `using PurrNet;`. Include `PurrNet.Runtime` when
PurrNet Lion supplies `PlayerID`. `Unity.Mathematics` has `float2` and `float3`, which `devices.mouse.position` and
others are; it is installed with Cheetah. Omit `UnityEngine.UI` if neither assembly uses it. The scenes a test loads are in the
build's scene list (File > Build Profiles).

## The tests

On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None` in the code of this page: the form with it is
deprecated there and gives a warning.

```csharp
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class ArenaTests
{
    PurrRunner runner;
    string held;
    bool tapSpace;

    // The keys the test holds, given to the match as this machine's input each frame
    void Press(ref PurrEmbedInput input)
    {
        input = default; // This test supplies all the devices
        if (held != null) Assert.IsTrue(input.Hold(held), $"Unknown key '{held}'");
        if (tapSpace)
        {
            Assert.IsTrue(input.Hold("space"));
            tapSpace = false; // Clear the request. Leave Space in this frame's input.
        }
    }

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        // Play makes the runner for you; a test makes its own
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.editInput += Press;
        Assert.IsTrue(runner.running, $"the game loads: {runner.message}");
        Session.Start(); // a match of this machine's own, whatever the runner's start flags say
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        runner.editInput -= Press;
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator TheHostsPlayerWalksRight()
    {
        // The match makes the host's player as it starts: wait for it
        Player me = null;
        var until = Time.realtimeSinceStartup + 10;
        while (me == null)
        {
            Assert.Less(Time.realtimeSinceStartup, until, "a player was made for the host");
            yield return null;
            foreach (var p in Object.FindObjectsByType<Player>(FindObjectsSortMode.None))
                if (p.isOwner) me = p;
        }

        var from = me.transform.position.x;
        held = "d";
        yield return new WaitForSeconds(1);
        held = null;
        Assert.Greater(me.transform.position.x, from + 2, "D moved the player right");
    }

    [UnityTest]
    public IEnumerator OneFrameOfSpaceFiresAShot()
    {
        var until = Time.realtimeSinceStartup + 10;
        while (!System.Array.Exists(Object.FindObjectsByType<Player>(FindObjectsSortMode.None), p => p.isOwner))
        {
            Assert.Less(Time.realtimeSinceStartup, until, "waiting for the host's player");
            yield return null;
        }
        tapSpace = true;
        while (Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length == 0)
        {
            Assert.Less(Time.realtimeSinceStartup, until, "waiting for the shot");
            yield return null;
        }
    }

    [UnityTest]
    public IEnumerator SpaceFiresAShotThatGoesAfterTwoSeconds()
    {
        yield return new WaitForSeconds(0.5f);
        held = "space";
        yield return new WaitForSeconds(0.2f);
        held = null;
        Assert.AreEqual(1, Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length, "one shot, however long Space is held");
        yield return new WaitForSeconds(2.5f);
        Assert.AreEqual(0, Object.FindObjectsByType<Projectile>(FindObjectsSortMode.None).Length, "the shot is gone after 2 seconds");
    }
}
```

- **The runner** (`PurrRunner`) is what plays the match on this machine. Play adds one for any scene with a simulated
  script; a test's scene is loaded by the test, so it adds one itself. `runner.running` is true once your game is loaded and can
  play a match, and `runner.message` says why not where it isn't.
- **`Session.Start()` starts the match.** A runner made by code has no start flags. One in the scene opens your
  [test room](network.md#your-test-room) with its flags, and `Session.Start()` plays alone in its place, with no network.
- **Before sending a command to a scene object**, wait for `target != null && target.entity != default`
  with a deadline, just as the test above waits for its player. The runner can start before that object
  represents an entity. After a scene change, look up the current object again.
- **If ticks advance but every scene object keeps a default entity**, check File > Build Profiles > Scene List.
  If you deleted and recreated the scene, its path can still look right while the list holds its old GUID.
  When `PurrBuild.Batch` reports a stale GUID, remove the entry, add the scene again at the same
  position and rebuild. Unity 6000.3 can keep the old GUID if a setup script replaces the list in
  one assignment. Prepare the complete replacement list first, preserving order and enabled flags.
  For the recreated scene use `new EditorBuildSettingsScene(new GUID(AssetDatabase.AssetPathToGUID(path)), enabled)`.
  Set `EditorBuildSettings.scenes = System.Array.Empty<EditorBuildSettingsScene>();` then assign the prepared list.
- **Keys** go through `runner.editInput` in PlayMode and in built players, including headless bots. Each runner frame
  starts with a fresh device read. Set `input = default;` first if the bot should ignore real devices. Call `Hold` for
  each key in a chord every frame you want it held. `Hold` returns false for an unknown name. Use the exact spelling in
  `PurrInputReader.Keys`, including `"a"`, `"digit2"` for the top row, `"numpad2"`, `"space"`, `"enter"`, `"leftArrow"`,
  `"leftShift"` and `"leftCtrl"`. Neither `"2"` nor `"Alpha2"` names a key here.
- **One-frame taps** work when the key is still held at the end of the runner's edit. All `editInput` subscribers
  edit the same input by reference, in subscription order. Only the final value reaches the game. If a scene bot
  and a PlayMode test both subscribe `Press`, the first call resets `tapSpace` and the second clears Space with
  `input = default;`. Subscribe once. If a guest bot shares the scene, subscribe it only when launching as a guest.
  Returning early from `Start` still leaves `Update` running.
- **Repeated taps** need a frame with the key up between presses. A frame can run zero or several ticks: a key let go and
  pressed again before a tick goes up in the next one and down in the one after, and more taps than one before a tick are
  one. Wait for the simulated press counter to advance before the next tap.
  There is no fixed minimum in milliseconds. Use a real-time timeout and assert the game result, since the tick
  that receives a key or command can affect a physics outcome.
- **Axes** use the project's Input Manager bindings. With the defaults, hold `"a"` for Horizontal -1 or `"d"` for +1.
  For a guest, edit the guest runner's input and wait for its owned player to appear. Check that player's movement
  before testing a collision or handoff. An unowned object reads the host's input.
- **The mouse** goes the same way, in the same callback: `input.mouseX` and `input.mouseY` are the pointer, in the
  screen's logical pixels from its **top** left (y goes down, unlike `Input.mousePosition`), and `input.mouseButtons` the
  held buttons, a bit each: left `1`, right `2`, middle `4` (`input.mouseButtons |= 1;` holds the left button).
- **What the match did** is read as a HUD reads it: the simulated objects' fields and transforms, as this frame
  shows them. Wait for it by frames or seconds (`yield return null`, `WaitForSeconds`); the match runs its ticks
  between them. Integer/bool fields update immediately; `float` and `Vector3` fields interpolate across frames between
  ticks, so in high-FPS headless `-batchmode -nographics` tests a newly set float (such as a cooldown jumping from `0`
  to `3.0`) may read a tiny blended value on its first frame unless marked `[Snap]` (e.g. `[Snap] public float stunTimer;`).
  Transforms glide between ticks the same way unless snapped (`entity.Snap()` in an `[On<T>]` handler).
- **A target to shoot at**: a scene of its own, with a `Player` placed in it that nobody owns. An object
  nobody owns reads the host's keys, so mark `Control` `[Simulate, With<Owner>]` to keep the target still. Put the
  scene in the build's scene list too. The match plays the scenes open as the runner starts, and the build's first
  scene isn't loaded unless it's one of them, a match the test starts again included.

## Find what doesn't agree: the desync check

Two machines that disagree are corrected by the server, which a player sees as a jump. The desync check runs every
tick twice and names the field that came out otherwise. A game whose simulated code is right has none. It costs time,
so turn it on to look for something, or in a test: code that isn't the same on every machine shows up there
before it shows up between two.

```csharp
runner.SetDesyncCheck(true); // re-simulates each tick and logs any divergence
```

## Save and restore the match

A checkpoint saves the host's world as bytes. Loading it starts a new session on this machine with that
world and the player who saved it. **Session ticks start at zero.** For example, a timer stored in the
world keeps its saved value, even if the session has only run for two ticks since loading.

```csharp
byte[] checkpoint = runner.SaveCheckpoint(out string said); // `said` is a status message even on success; check `checkpoint != null`
// ... advance the match and mutate state ...
bool restored = runner.LoadCheckpoint(checkpoint, out string loadSaid);
```

After a code change, the loader matches fields by name. Check the return value before testing the restored world.

For a direct connection, loading on the host ends the old connection. Test that the guest disconnects,
open the restored match again, then reconnect the guest. Compare a saved field on both machines after
the guest joins.

**One boat per player number**

Save with two players and one boat each. Load on the host and check **before reopening**.
Only the saving player is in the new session, but both boats and their owner numbers are
still in the world. The load sends no `PlayerLeft` for the absent guest. Counting boats
cannot tell you who is connected.

A new guest can get the old number, and their join has `e.rejoined` true whoever they are
([Who comes back to a saved match](saved.md#who-comes-back-to-a-saved-match)). If every join spawns a boat, both
peers can now see three boats with owners 1, 2 and 2. For shared boats that anyone in the same slot may
use, check for that slot's boat before spawning. If the guest gets a different number,
the old boat stays in the world until your game retires or reassigns it.

When number 2 joins again, check on both peers that there are two boats, one per owner,
and that boat 2 kept its saved seat. For private characters or inventory, keep the match
closed until you have removed guest control of saved objects. Verify a stable account ID
before granting control again. A reused player number cannot identify a returning person.

- `SaveCheckpoint(out string said)` returns a complete deterministic binary snapshot (`byte[]`, non-null on success) and populates `said` with a status/error sentence; `LoadCheckpoint(bytes, out string said)` returns `true` when restored.
- `LoadCheckpoint` clears the old Time Travel recording. Wait for the next frame before reading
  `runner.status.verifiedTick`. The tick in the load message identifies the save in the previous session.
- In a standalone UDP test, call `Session.Open(port)` again on the host after loading. Once the host
  is open, call `Session.Connect("127.0.0.1", port)` on a guest running on the same machine.
  See [Saving the match to disk](saved.md#saving-the-match-to-disk).
- If your test or editor script imports both `System.IO` and `PurrNet.Cheetah`, spell out `System.IO.File`,
  `System.IO.Path` and `System.IO.Directory` to avoid `CS0104`. You can also alias each name, as in
  `using File = System.IO.File;`.

## Play at a build's speed

Play compiles your simulated code in pieces, so an edit is quick. Most of it runs as fast as in the finished game, but
some calls between your files are slower. To see how fast the match really is, press the orange button beside Unity's Play button, **Play Optimized**. It fills while the game
compiles, then Play starts, and it keeps moving for as long as you're playing optimized. Press it again to stop.

- Code gains if it often calls methods in other files that are long or change what they're given. The rest runs the
  same in both.
- A change to your code takes several seconds longer to compile, so use Unity's own Play button while you work on the
  game.
- Views and other scripts still run in the editor. Make a build to measure those.

If you can't see the button in Unity 6000.3 or newer, right-click the main toolbar and turn on **Cheetah > Play
Optimized**.

## Recording, replaying and going back in time

On the machine that runs the match, the runner can record every tick, show an earlier one again, and replay a
recording while it checks that each tick comes out the same: the world after each replayed tick has the hash it had
when it was played.

To pause gameplay for everyone, use the [match time scale](time-scale.md). Time Travel controls
only this machine. A guest inspecting an earlier tick can fall behind while the host keeps playing.

Compare hashes across machines only for the same verified tick of the same full world. With visibility filtering,
the server holds private state and each player can have a different world. Compare the public fields that should
agree and check separately that private data stays hidden. A zero live hash is insufficient evidence of agreement.
Pause and select a tick kept by both machines before reading the hash.

The editor's window for it is **Tools > PurrNet Cheetah > Time Travel**; a test does the same through `PurrRunner`:

```csharp
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class ReplayTests
{
    PurrRunner runner;

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Session.Start();                                    // a match of this machine's own
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator TheMatchReplaysTheSame()
    {
        yield return new WaitForSeconds(2);                  // play something

        Assert.IsTrue(runner.Pause(), runner.travel.why);
        byte[] recording = runner.Recording();               // the match from its start, null with nothing recorded
        uint last = runner.travel.last;
        Assert.IsTrue(runner.ShowTick(last));
        ulong played = runner.travel.hash;                   // the world after the last tick

        Assert.IsTrue(runner.Replay(recording), runner.travel.refused);
        yield return null;
        Assert.IsTrue(runner.ShowTick(last), $"Replay stopped at {runner.travel.checkedTo}, unreadable {runner.travel.unreadable}");
        yield return null;
        Assert.AreEqual(0u, runner.travel.differs, "the first tick that came out otherwise");
        Assert.AreEqual(0u, runner.travel.unreadable, "the first tick this build couldn't replay");
        Assert.AreEqual(runner.travel.last, runner.travel.checkedTo);
        Assert.AreEqual(played, runner.travel.hash);

        runner.EndReplay();                                  // back to the match, paused where it was
        runner.Resume();
    }
}
```

What is kept is set on the runner:

- **`timeTravel`**: `PurrTimeTravel.Editor` (what a new runner has), `EditorAndPlayers` (built players too, so a
  tester's recording comes with a bug report) or `Off`.
- **`keepSeconds`** (10): how many seconds of the latest ticks show at once. Earlier ones are made again from the
  recording's start, which takes longer.
- **`KeepTicks()`** applies the two after you change them while the match runs. A match that wasn't recorded is
  recorded from then on.

| Call | What it does |
|---|---|
| `Pause()`, `Resume()` | stops the match at its latest tick, and lets it go on. While a recording shows: stops and plays it |
| `Step()` | one tick on |
| `ShowTick(tick)` | shows the world after `tick` ticks, from `Travel.first` to `Travel.last` |
| `ContinueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `Recording()`, `SaveRecording(path)` | the match's recording as bytes, or written to a `.purrrec` file |
| `Replay(bytes)`, `ReplayFile(path)` | shows a recording from its first tick, paused; the match waits |
| `EndReplay()` | back to the match, paused where it was |

Each but `Recording()` and `EndReplay()` returns `false` when it can't be done. `travel.why` says why the match can't
pause, and `travel.refused` why the last recording wasn't taken.

**Reading a Unity object in a test.** Read the fields you want directly, for example `board.seats`.
Cheetah uses those reads to decide which values to copy to Unity. Reflection alone can return the
starting value even after the match changes it. Cheetah tracks each field separately. A direct read of
`board.seats` lets reflection see its updated value too, but doesn't cause `board.score` to update.
For a privacy test, read the same fields on both runs and include any displayed values derived from the secret.

**Counting events while travelling.** In a live match, network rollback won't repeat a confirmed
event. Playing a recording deliberately delivers events again to both `[On<T>, Local]` and
`[On<T>, Local, Verified]` handlers. If you hear a joint break live and play through it once,
each handler can count two calls for the same break.

`ShowTick` can also deliver events when you revisit a tick. Holding the same tick on screen
doesn't repeat them, and a jump can skip events between the two ticks. Neither `ShowTick` nor
`ContinueFromHere` rewinds `[Local]` fields on a Unity object. For a count that follows the
world you see, increment a simulated field in the simulated event handler and read it in `[View]`.

`runner.travel` (a `PurrTravel`) says where it is, as of the last call or frame:

| Field | What it is |
|---|---|
| `state` | `Off` (nothing is kept), `None` (no match it can pause), `Live`, `Paused` or `Replay` |
| `first`, `last`, `shown` | the first and last tick that show, and the one shown |
| `kept` | the first tick that shows at once |
| `hash` | the hash of the selected snapshot |
| `checkedTo` | replaying: how many ticks were made again and checked |
| `differs` | ...the first tick whose world wasn't the recording's, 0 for none. `expected` and `got` are its two hashes |
| `unreadable` | ...the first tick this build couldn't replay, 0 for none |
| `otherBuild` | the recording is from a build with other simulation code (1) or other data (2, whose ticks aren't checked) |

### Continue from an earlier tick

Continuing cuts off later history and resumes play from the selected world. The server keeps counting
ticks it has already processed. The verified tick can therefore be ahead of the latest tick in the
history, even in a solo test. Use the history's own range when selecting a snapshot.

When the host continues from an earlier tick, guests receive the replacement world and start a new
history there. If both machines see the whole world, compare hashes at the same history tick after
the jump, once both machines have confirmed it.

For a two-peer race test, have the host cut back to before the finish. Wait for the connected
guest to show the unfinished race before finishing again. Check that each peer shows one trophy
even if its verified handler has run twice. Rejoin from a fresh client and check the trophy in
match state without waiting for a past event. If the players have different visibility, compare
the public result and check each player's private fields separately.

To test this without exporting a recording, start a solo match with history enabled from the start.
Use a section with no player input or commands.

1. Pause at history tick 295. Show tick 270, wait for that snapshot and save its nonzero hash.
2. Show tick 175, wait for it to appear and continue from there. Check that the old future is gone.
3. When the history reaches 295 again, pause and compare the hash at 270. With identical inputs and
   no intervening edits it should match. The server can now report verified tick 415 because it also
   processed the 120 discarded ticks.

With players of other machines in the match, pausing stops only what this machine shows: the match goes on behind it,
and resuming shows its latest tick.

While it does, `background` is 1.

## Change a script while playing

Change the code inside a `[Simulate]` method while the game plays, and save. A moment later the match runs the new code,
keeping its state. This works for all the code the match runs: `[Simulate]` and `[On<T>]` methods, commands, and the
methods they call. You can add a new `[Simulate]` method too.

Everything else waits until you stop Play, and the Console tells you:

- A new field, command, class or script file.
- Code that isn't part of the match: `Update`, `[View]` and `[Local]` methods, and ordinary scripts.

Playing with others? They can take your changes too: see [Shared Play](shared-play.md). If you want all code to wait
until you stop Play, turn off **Apply simulated C#** in **Project Settings > PurrNet Cheetah**.

## Running them

In the editor: Window > General > Test Runner, PlayMode. From a command line, after the editor has built the game
(saving a script does; `-executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch` builds it in batch mode):

```
Unity -batchmode -nographics -projectPath . -runTests -testPlatform PlayMode -testResults results.xml
```

`-runTests` builds the game first where it is out of date, as Play does. What that build writes of the game's C#
(a simulated field or class added) is compiled only when Unity next opens, so after changing simulated scripts run
`Unity -batchmode -nographics -quit -projectPath . -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch` first, then
the tests. `PurrBuild.Batch` ends with 1 where the game has errors, and prints them.
Opening the editor alone can return 0 even when Cheetah reports a missing prefab. If an editor
script creates your scenes or prefabs, run it before this build and check the build's exit code.

On a fresh project, run that separate build before the first PlayMode test too. If the Test Runner says
`Files generated by test without cleanup`, check the paths. Files under
`Packages/dev.purrnet.cheetah.generated` belong to the game build. Keep them so Unity can compile them
when it opens for the tests. Check other paths separately for files the test should clean up.

## Two machines, headless

The editor's test hosts, and a built player of the same project, started from the test with `-batchmode -nographics`,
joins it on this machine. Put this plain script on its **own root GameObject** in the game's first scene.
Joining a host in another scene replaces this one. Keep the bot alive through that and have a new copy skip the join.
Keep simulated identities off the bot's root and its children, or a scene search can find an old solo copy.
The example uses a scene without a transport. For Lion's UDP Transport, use the changes below.
With `-report`, the guest waits for its owned player, holds D and writes a verified tick and hash.

```csharp
using System;
using System.Collections;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class CommandLineJoin : MonoBehaviour
{
    static bool attempted;

    static void Drive(ref PurrEmbedInput input) { input = default; input.Hold("d"); }

    IEnumerator Start()
    {
        var args = Environment.GetCommandLineArgs();
        var at = Array.IndexOf(args, "-join");
        if (attempted || at < 0 || at + 1 >= args.Length) yield break;
        attempted = true;
        DontDestroyOnLoad(gameObject);
        Session.Connect("127.0.0.1", int.Parse(args[at + 1]));
        var report = Array.IndexOf(args, "-report");
        if (report < 0 || report + 1 >= args.Length) yield break;

        var deadline = Time.realtimeSinceStartup + 45;
        while (Time.realtimeSinceStartup < deadline)
        {
            yield return null;
            var runner = PurrRunner.current;
            if (runner == null || runner.status.server != 0) continue;
            var players = FindObjectsByType<Player>(FindObjectsSortMode.None);
            if (players.Length != 2 || !Array.Exists(players, p => p.isOwner)) continue;

            runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
            runner.KeepTicks();
            uint tick = runner.status.verifiedTick + 60;
            runner.editInput += Drive;
            while (runner.status.verifiedTick < tick && Time.realtimeSinceStartup < deadline)
                yield return null;
            runner.editInput -= Drive;
            if (runner.status.verifiedTick < tick || !runner.Pause()) break;
            yield return null;
            if (!runner.ShowTick(tick) || runner.travel.shown != tick || runner.travel.hash == 0) break;
            System.IO.File.WriteAllText(args[report + 1], $"{tick} {runner.travel.hash:X16}");
            Application.Quit(0);
            yield break;
        }
        Debug.LogError($"Guest failed to join or inspect the tick. {PurrRunner.current?.message}");
        Application.Quit(1);
    }
}
```

The host records from the start. The guest chooses a tick after joining, so a slow launch can't miss a fixed target.
The host reads the report after the guest exits and selects that same tick. Use this comparison for a match
where both players see the full world.

```csharp
using System.Collections;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

public class TwoMachineTests
{
    const int Port = 47613;
    PurrRunner runner;
    Process player;

    static string ReadShared(string path)
    {
        using var file = new System.IO.FileStream(path, System.IO.FileMode.Open,
            System.IO.FileAccess.Read, System.IO.FileShare.ReadWrite | System.IO.FileShare.Delete);
        using var reader = new System.IO.StreamReader(file);
        return reader.ReadToEnd();
    }

    [UnitySetUp]
    public IEnumerator Open()
    {
        yield return SceneManager.LoadSceneAsync("Arena");
        runner = Object.FindAnyObjectByType<PurrRunner>();
        if (runner == null) runner = new GameObject("Purr").AddComponent<PurrRunner>();
        Assert.IsTrue(runner.running, $"the game loads: {runner.message}");
        Session.Start(); // a match of this machine's own, which the test opens
    }

    [UnityTearDown]
    public IEnumerator Close()
    {
        if (player != null)
        {
            if (!player.HasExited) player.Kill();
            player.Dispose();
            player = null;
        }
        Object.Destroy(runner.gameObject);
        yield return null;
    }

    [UnityTest]
    public IEnumerator ABuiltPlayerJoins()
    {
        runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
        runner.KeepTicks();
        Session.Open(Port); // listens on the port: no transport to add
        var exe = System.IO.Path.GetFullPath("Builds/Arena/Arena.exe");
        Assert.IsTrue(System.IO.File.Exists(exe), $"build the player into {exe} first");
        var report = System.IO.Path.GetFullPath($"peer-{System.Guid.NewGuid():N}.txt");
        var args = $"-batchmode -nographics -join {Port} -report \"{report}\" -logFile \"{report}.log\"";
        player = Process.Start(new ProcessStartInfo(exe, args)
        {
            UseShellExecute = false,
            CreateNoWindow = true,
        });

        var until = Time.realtimeSinceStartup + 60;
        while (Object.FindObjectsByType<Player>(FindObjectsSortMode.None).Length < 2)
        {
            Assert.IsFalse(player.HasExited, $"the player ended: see {report}.log");
            Assert.Less(Time.realtimeSinceStartup, until, $"a second player joined: {runner.message}");
            yield return null;
        }
        while (!player.HasExited)
        {
            Assert.Less(Time.realtimeSinceStartup, until, $"guest timed out: see {report}.log");
            yield return null;
        }
        Assert.AreEqual(0, player.ExitCode, $"see {report}.log");
        Assert.IsTrue(System.IO.File.Exists(report), $"Guest wrote no report. See {report}.log");
        var parts = ReadShared(report).Split(' ');
        var tick = uint.Parse(parts[0]);
        Assert.IsTrue(runner.status.verifiedTick >= tick && runner.travel.first <= tick);
        Assert.IsTrue(runner.Pause(), runner.travel.why);
        yield return null;
        Assert.IsTrue(runner.ShowTick(tick));
        Assert.AreEqual(tick, runner.travel.shown);
        Assert.AreEqual(parts[1], runner.travel.hash.ToString("X16"), $"world at tick {tick}");
    }
}
```

- **The player is built from the same scripts and scenes** as the editor plays, or its join is refused with a sentence
  that says so ([When a join is refused](refused-join.md)): build it again after a change (File > Build Profiles, or
  `BuildPipeline.BuildPlayer` in an editor script), with the scene that has `CommandLineJoin` in its list.
  `BuildPipeline.BuildPlayer` builds the target's simulation too. It checks that the C# bindings Unity
  already compiled match that build. On a clean project or after changing the game, run
  `PurrNet.Cheetah.Editor.PurrBuild.Batch` in a separate editor invocation first so Unity can compile
  the generated bindings before building the player. Opening the editor alone can exit successfully
  even when the simulation has build errors. Check the exit code of `PurrBuild.Batch`.
  If the player build reports warnings in `report.summary.totalWarnings` but the editor log omits them,
  iterate over `report.steps` and print each warning in `step.messages` from the returned `BuildReport`.
  Then run the two-process test.
- **`Session.Open(port)` needs no transport**: with nothing else in the scene it listens on that port, and
  `Session.Connect("127.0.0.1", port)` joins it with no relay.
- **With Lion's UDP Transport**, set `Port` to the transport's Server Port (default 5000).
  Use `Session.Open()` on the host. In the bot replace the `Session.Connect` line with
  `Session.Join("127.0.0.1:" + args[at + 1]);` so both machines use the same transport.
  See [Where a match is played](network.md).
- **Check the join on both machines.** `runner.running` only tells you the game is loaded. It stays true
  after a refusal. Wait with a deadline for the host to see the second player and for the guest to see its
  owned player in that match. Wait for the expected list entries before indexing them on the guest.
  If the connection fails before the request reaches the host, the host has no join to report.
  Capture exceptions from the guest's connection call as well as disconnect reasons.
  On failure, include the guest's `runner.message` in its test output. A refusal reason can appear there
  without Unity writing it to `-logFile`. Use a fresh log path for each run. On Windows, open it with
  `FileAccess.Read` and `FileShare.ReadWrite | FileShare.Delete` in case a writer still holds the file.
  `ReadShared` above does this for the report. It allows a concurrent writer, so wait
  for the guest to exit before treating the file as complete.
- **Confirm the last action before leaving.** A guest can see its own predicted delivery before the
  host has accepted it. Wait for a verified delivery event or for the host to report the new total
  before calling `Session.Leave()`. Give the wait a deadline and report the last `runner.status.verifiedTick`.
- **Compare the same verified tick.** Enable time travel on both machines before the action. In a built
  test player, set `runner.timeTravel = PurrTimeTravel.EditorAndPlayers` and call `runner.KeepTicks()`.
  After a checkpoint restore, share a future history tick such as `runner.status.verifiedTick + 260`
  from the reopened host. The game clock can have a different origin.
  In a fresh match, if the peers can't share a file, save `Match.tick` in the simulated join handler when the second player joins. Both tests
  can then choose that field plus the same offset. For example, a join at tick 27 and an offset of 260
  give tick 287 on both machines, regardless of when each test first sees the join. Keep enough history
  for both peers to inspect that tick.
  Wait with a deadline until `runner.status.verifiedTick` reaches the agreed tick on each peer.
  Call `runner.Pause()`, yield a frame and call
  `runner.ShowTick(agreed)`. Require both calls to succeed and `runner.travel.shown == agreed` before
  comparing `runner.travel.hash` for full worlds. After `runner.Step()`, yield a frame before reading views.
- In teardown, clean up any persistent objects the test created outside the runner. A surviving object
  can still hold the previous match's values.
