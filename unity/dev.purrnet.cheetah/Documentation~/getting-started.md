<!-- Written by the framework's docs tool from its shared page getting-started.md: edit that page and write it again, not this file. -->

# Your first game

A cube for each player, moved with the arrow keys, played by two people. It takes two scripts and about ten minutes.
Every page is listed in [index.md](index.md).

Cheetah supports Unity 2022.3 and newer. Unity 7 is in beta, so support for it is too. You also need
[git](https://git-scm.com/downloads), which Unity installs packages with.

## 1. Install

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

The first build downloads `purr`, the program that builds your game, at the version that fits (about 70 MB).
Play waits until it is there.

## 2. Write a simulated script

A player who moves with the arrow keys.

Save it as `Mover.cs`:

```csharp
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

A class that derives from `SimulatedIdentity` is part of the match. The server is in charge of it, your own moves show at once, and every
machine ends up with the same result.

Something has to make a player for each person who joins.

Save it as `Spawner.cs`:

```csharp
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

Fields are the match's state. They are the same on every machine, rolled back with the match and checked each tick.

`Match.deltaTime` in a simulated method is the tick's length.

To spawn players with no code, use **Add Component > PurrNet Cheetah > Player Spawner** in place of this class. It has a
prefab, spawn points, and what happens when a player leaves.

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

## 4. Press Play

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

## 5. Play with someone

### Online, with a room code

With no `NetworkManager` in the scene, this is how a game goes online: one player opens a room and the others type its
code. In the editor it works in a new project as it is, with no account, no linked project and no setting to change. So
does a web build [published to a temporary link](share-link.md). Any other build needs a [linked project](link-project.md), which is free.

```csharp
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

## Before you write more

- **Simulated code changes only the match.** What only this machine shows (an animation, a sound, particles, UI) goes
  in a `[View]` method, which runs every frame, or once from inside a simulated method
  ([What only this machine shows](views.md)).
- **A `[Local]` field is this machine's own.** It isn't sent, rolled back or checked. Every other field is the
  match's ([Simulated scripts](scripts.md)).
- **Plain scripts read the match and change nothing of it.** A HUD reads a simulated object's public fields as this
  frame shows them; to change something it sends a command ([Commands](commands.md)).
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
- **Errors say what to write.** A line simulated code can't run is refused with the fix, at its line.

## Next steps

- **Existing scripts**: select them in the Project window, then right-click > **PurrNet Cheetah > Make
  Simulated...**. It shows every change before it writes anything, and lists what it left for you
  ([Making your scripts simulated](porting.md)).
- **Inspector**. Look for an **S** on [component headers](hints.md).
  In Play its fields are the match's: change one there and the match goes on with it.
- **Physics**: your colliders are the match's as you made them. A body the match moves is a `PurrRigidbody` (Add
  Component > PurrNet Cheetah > Purr Rigidbody; in 2D, `PurrRigidbody2D`), with the fields and members of Unity's
  `Rigidbody`; an object with Unity's own `Rigidbody` stays Unity's, outside the match. Right-click a `Rigidbody`
  to make it the match's ([Physics](physics.md), [2D physics](physics2d.md)).
- [A whole small game](shooter.md): players, shots, hits, a score, a HUD and effects.
