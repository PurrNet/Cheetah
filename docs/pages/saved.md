---
title: What this machine saved
features: [simulated-classes, views-separation]
---

What a machine saved (a best score, a volume, the last name typed) is that machine's: each player's machine has its
own, and the match is the same on every machine, so the match can't read it. Keep such a value in a {{local-field}},
which is this machine's: the match doesn't keep it, send it or check it. Read and write it in this machine's code,
which reads the match's values too.

```csharp unity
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

```gdscript godot file=game_manager.gd
class_name GameManager
extends SimulatedIdentity

const SAVED := "user://saved.cfg"

var score := 0
var _high_score := 0                                    # starts with _: this machine's


func _ready() -> void:
	var saved := ConfigFile.new()                       # this machine's code
	if saved.load(SAVED) == OK:
		_high_score = saved.get_value("best", "high_score", 0)


#@simulate
func _play(_delta: float) -> void:
	score += 1


func _process(_delta: float) -> void:                   # this machine's, every frame
	if score > _high_score:
		_high_score = score
		var saved := ConfigFile.new()
		saved.set_value("best", "high_score", _high_score)
		saved.save(SAVED)
```

```csharp godot-csharp
public partial class GameManager : SimulatedIdentity
{
    const string Saved = "user://saved.cfg";

    public int Score;
    [Local] int highScore;

    public override void _Ready()                       // no mark: plain C#, on each machine
    {
        var saved = new ConfigFile();
        if (saved.Load(Saved) == Error.Ok) highScore = (int)saved.GetValue("best", "high_score", 0);
    }

    public override void _Process(double delta)         // no mark: plain C#, every frame
    {
        if (Score > highScore)
        {
            highScore = Score;
            var saved = new ConfigFile();
            saved.SetValue("best", "high_score", highScore);
            saved.Save(Saved);
        }
    }
}
```

```ts web
import { local, Simulated, view, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class GameManager extends Simulated {
    score: i32 = 0;
    @local highScore = -1;                              // this machine's; -1 until read

    @view keepBest(model: Object3D) {                   // the page's, every frame
        if (this.highScore < 0) this.highScore = Number(localStorage.getItem("highScore") ?? 0);
        if (this.score > this.highScore) {
            this.highScore = this.score;
            localStorage.setItem("highScore", String(this.highScore));
        }
    }
}
```

```cpp unreal
UCLASS()
class UBestScore : public USaveGame                             // Unreal's own: a file of this machine's
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 HighScore = 0;
};

UCLASS()
class AGameManager : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Score = 0;
	int32 HighScore = 0;                                        // no UPROPERTY: this machine's

	virtual void BeginPlay() override                           // Unreal's, on each machine that shows the Actor
	{
		Super::BeginPlay();
		if (const UBestScore* Saved = Cast<UBestScore>(UGameplayStatics::LoadGameFromSlot(TEXT("Best"), 0))) HighScore = Saved->HighScore;
	}

	virtual void Tick(float DeltaSeconds) override              // Unreal's
	{
		Super::Tick(DeltaSeconds);
		if (Score <= HighScore) return;
		HighScore = Score;
		UBestScore* Save = NewObject<UBestScore>();
		Save->HighScore = HighScore;
		UGameplayStatics::SaveGameToSlot(Save, TEXT("Best"), 0);
	}
};
```

- This machine's code reads the match's values (the score) and writes this machine's fields. A line that only shows,
  such as a label reading "Best: " and the best score, may read the field too.
- The match's own code never reads or writes it: comparing the score with the best score there would make each machine
  decide differently, and is refused at that line with where to write it. Put that test in this machine's code, as
  above; or, to compare as the match sends an event, in a {{local-handler}}, which hears it on this machine and carries
  what it needs on the event.
- Where every machine should have the value (a choice the player saved that changes the game), send it as a command
  from this machine's code: the server takes it into the match, and every machine has it from then on
  ([Commands](commands.md)).

:::unity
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

```csharp unity fragment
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
:::

:::godot godot-csharp
A [checkpoint](testing.md) restores the match. Godot can replace the nodes that display it.
The scene root itself can be a `SimulatedIdentity` or `SimulatedIdentity2D`. Repeated loads restore
the saved hierarchy, including nested children spawned before the save. A plain parent is optional.
After a successful load, discard cached node references, wait until the runner has shown the restored
world, then look up each node again by a stable game ID. Reconnect any signals you wired by hand.
For example, an undo button can keep a gear's grid cell and find the gear at that cell after restore.
Keep the button on a plain UI node that survives the load.

After an update with other scenes, each saved object is still shown by the scene it was saved with, also where you moved or
renamed the file. One whose scene is gone stays in the match and isn't shown, and the output names it. A node of the main
scene is known by its path, so one you rename or move in the tree is another node.
:::

:::godot
A `ConfigFile` in `user://` holds what this machine saved. A field whose name starts with `_` is this machine's.
`_ready`, `_process` and a function with `@local` above it run on this machine, and the match never reads them. Simulated code that names a `_` field is refused (`PGD0074`):
move the line to `_process`, or drop the `_`.
:::

:::godot-csharp
A `ConfigFile` in `user://` holds what this machine saved. `_Ready` and `_Process` with no mark are plain C#, run on
each machine. The simulation's own methods (`[Simulate]`, `[On<T>]`, `[Command]`) never read or write a `[Local]`
field: such a line is refused, with where to write it. A line of a simulated method that sets only this machine's
fields can be wrapped where it stands: `View(() => shown = Score);` runs on each machine once the tick has run there.
:::

:::web
`localStorage` holds what this page saved. A `@view` method and an `@on(T) @local` method are the page's. Simulated
code that reads or writes a `@local` field is refused (`PTS0002`): use it in a `@view` method.
:::

:::unreal
A `USaveGame` holds what this machine saved. `BeginPlay` runs on each machine as Unreal shows the Actor, a machine that joins
the match later too, so every player's screen has its own best score. In a Blueprint, use a variable with **Replication** at
None in Event BeginPlay and Event Tick, and Unreal's own **Save Game to Slot**.

## Saving the match to disk

For a **Continue** button, save the match itself: `SaveCheckpoint` gives it as bytes, which go in a `USaveGame` as anything
else does. It has the match's world, its tick and the player who saved it, and nothing of this machine's own.

```cpp unreal fragment
UCLASS()
class UMatchSave : public USaveGame { GENERATED_BODY() public: UPROPERTY() TArray<uint8> Match; };

// In a widget. Match is GetGameInstance()->GetSubsystem<UPurrMatch>()
void UPauseMenu::Save()
{
	UMatchSave* File = NewObject<UMatchSave>();
	FString Message;
	if (Match->SaveCheckpoint(File->Match, Message)) UGameplayStatics::SaveGameToSlot(File, TEXT("Continue"), 0);
	else Line->SetText(FText::FromString(Message));             // why it can't be
}

void UPauseMenu::Continue()
{
	const UMatchSave* File = Cast<UMatchSave>(UGameplayStatics::LoadGameFromSlot(TEXT("Continue"), 0));
	FString Message;
	if (File && !Match->LoadCheckpoint(File->Match, Message)) Line->SetText(FText::FromString(Message));
}
```

In a Blueprint they are **Save Checkpoint** and **Load Checkpoint** of Purr Match.

- **From a menu**, open the level first and load once `Match->IsRunning()`. The saved match may be in another level by then,
  which opens by itself.
- **Only the machine that runs the match's server saves it.** Others in the match play on. Loading ends the match for them:
  open the room again, and they join it with its new code.
- **A few frames pass** until the Actors show what was loaded, so wait for the state you expect before you send a command.
- **After a code change** fields are matched by name, and some may start again. `Message` says what was dropped, on success
  too. Keep the last save until a new one is written.
:::

## Who comes back to a saved match

A loaded [checkpoint](testing.md#save-and-restore-the-match) starts a session with the player who saved it, and nobody
hears `PlayerLeft` for the others. As each one joins it, the match hears them join with {{rejoined}} true, since their
player number was in the saved match ([A player who comes back](events.md#a-player-who-comes-back)).

**Only the player who saved it is known to be the same person.** The others get their numbers in the order they join, so a
friend may come back as the player somebody else was, with what that player had. Where that matters, keep what a
person owns by their [account](who-joins.md#when-a-player-number-is-reused), in storage you trust.
