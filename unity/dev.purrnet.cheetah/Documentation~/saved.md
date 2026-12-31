<!-- Written by the framework's docs tool from its shared page saved.md: edit that page and write it again, not this file. -->

# What this machine saved

What a machine saved (a best score, a volume, the last name typed) is that machine's: each player's machine has its
own, and the match is the same on every machine, so the match can't read it. Keep such a value in a `[Local]` field,
which is this machine's: the match doesn't keep it, send it or check it. Read and write it in this machine's code,
which reads the match's values too.

```csharp
public partial class GameManager : SimulatedIdentity
{
    public int Score { get; private set; }
    [Local] int highScore;

    void OnEnable()                                     // no mark: plain C#, on each machine that shows the object
    {
        highScore = PlayerPrefs.GetInt("HighScore", 0);
    }

    void Update()                                       // no mark: plain C#
    {
        if (Score > highScore)
        {
            highScore = Score;
            PlayerPrefs.SetInt("HighScore", highScore);
        }
    }
}
```

- This machine's code reads the match's values (the score) and writes this machine's fields. A line that only shows,
  such as a label reading "Best: " and the best score, may read the field too.
- The match's own code never reads or writes it: comparing the score with the best score there would make each machine
  decide differently, and is refused at that line with where to write it. Put that test in this machine's code, as
  above; or, to compare as the match sends an event, in a method marked `[On<T>, Local]`, which hears it on this machine and carries
  what it needs on the event.
- Where every machine should have the value (a choice the player saved that changes the game), send it as a command
  from this machine's code: the server takes it into the match, and every machine has it from then on
  ([Commands](commands.md)).

`PlayerPrefs` holds what this machine saved.

- `OnEnable` with no mark runs on each machine as Unity shows the object, a machine that joins the match later too,
  so every player's screen has its own best score. `Update` with no mark is plain C# too.
- A line that only shows, such as `scoreText.text = "Best: " + highScore;`, may read the field.
- The simulation's own methods (`[Simulate]`, `[On<T>]`, `[Command]`) never read or write it: `if (Score > highScore)`
  in one of them is refused at that line. To compare as the match sends an event:

  ```csharp unity fragment
  [On<GameOver>, Local]
  void OnGameOver(GameOver e)                         // the match sends `new GameOver { score = Score }`
  {
      if (e.score > highScore) { highScore = e.score; PlayerPrefs.SetInt("HighScore", highScore); }
  }
  ```

  A line of a simulated method that sets only this machine's fields can be wrapped where it stands:
  `View(() => shown = Score);` runs on each machine once the tick has run there.
- Setting a field from `PlayerPrefs` on a line the simulation runs is refused, and the message names the lines to
  write: `[Local] int highScore;` and `void OnEnable() { highScore = PlayerPrefs.GetInt("HighScore", 0); }`.

## Saving the match to disk

For a **Continue** button, save a checkpoint on the host (including solo). It contains the server's world,
tick and the saving machine's player. Local fields and preferences stay on each machine. Use plain Unity
code with a reference to `PurrNet.Cheetah.Runtime` and a running `PurrNet.Cheetah.Unity.PurrRunner`.

```csharp
// In a menu method taking a PurrRunner runner and a bool load.
var path = System.IO.Path.Combine(Application.persistentDataPath, "islands.checkpoint");
try
{
    if (load)
    {
        if (!System.IO.File.Exists(path)) return;
        var bytes = System.IO.File.ReadAllBytes(path);
        if (!runner.LoadCheckpoint(bytes, out var reason)) Debug.LogError(reason);
    }
    else
    {
        var bytes = runner.SaveCheckpoint(out var reason);
        if (bytes == null) { Debug.LogError(reason); return; }
        System.IO.File.WriteAllBytes(path, bytes);
    }
}
catch (System.IO.IOException error) { Debug.LogError(error.Message); }
catch (System.UnauthorizedAccessException error) { Debug.LogError(error.Message); }
```

On the next launch, wait for `runner.running`, then load once from the menu. Loading starts a match from the checkpoint, and
its level takes the menu's place, as when you join. If it fails, the player is still in the menu. In a match of this
machine's own already, it replaces that one and clears its time travel history. A launch set up to join another machine
cannot load a checkpoint. Only the host can save, so keep the file on the machine that will resume play.

A successful `LoadCheckpoint` doesn't mean Unity has displayed the restored objects yet. You can
still see the old objects, then an empty scene, then the restored objects with the same instance IDs.
In a test, change a visible value after saving and check that change before loading. For example,
save with the gate closed, open it and wait until it looks open. After loading, find the gate again
each frame until it exists and reads closed. Give the wait a deadline. Checking only that a gate
exists can pass on the old scene. Wait for the restored state before sending a command to the
gate. A command sent as soon as `LoadCheckpoint` returns can miss the restored object.

The tick in the load message tells you when you saved. The new session counts from zero. For example,
if you save at tick 85 with three rescues left, the restored world starts with three rescues left and
`runner.status.verifiedTick` counts ticks since loading.

**If other players are connected**, saving lets them keep playing. Loading ends the old session.
For a standalone direct connection with host migration off, guests can receive
`Session.Disconnected` with `ServerLeft` and an empty message. That reason alone cannot tell them
whether the host loaded a checkpoint. Offer a way to rejoin.

The save includes the guest's simulated objects. A rescuer following a route can keep moving
after the load, even with no guest connected. The restored world starts a new session, so do
not depend on a `PlayerLeft` event from the previous session to clear those orders. Pause
or cancel outstanding orders in game logic if they require a connected player.

1. On the host, after `LoadCheckpoint` succeeds, call `Session.Open(port)` again if you opened the
   match from code. Wait until `runner.status.open` is nonzero.
2. On each guest, call `Session.Connect(address, port)` again. The host sends the restored world.
3. Check ownership after joining, as in [Who comes back to a saved match](#who-comes-back-to-a-saved-match).

Both operations need a build with the game’s data layout. Check the return value even when the status
message has text. After a code change, fields are matched by name and some may reset. Keep a backup
before overwriting a save, and try a fresh launch with the player build you plan to ship.

**After an update** with other prefabs and scenes, each saved object is still shown by the prefab or scene object it was
saved with, also where you moved or renamed the file. One whose prefab or scene object is gone stays in the match and isn't
shown, and the Console names it.

## Who comes back to a saved match

A loaded [checkpoint](testing.md#save-and-restore-the-match) starts a session with the player who saved it, and nobody
hears `PlayerLeft` for the others. As each one joins it, the match hears them join with `e.rejoined` true, since their
player number was in the saved match ([A player who comes back](events.md#a-player-who-comes-back)).

**Only the player who saved it is known to be the same person.** The others get their numbers in the order they join, so a
friend may come back as the player somebody else was, with what that player had. Where that matters, keep what a
person owns by their [account](who-joins.md#when-a-player-number-is-reused), in storage you trust.
