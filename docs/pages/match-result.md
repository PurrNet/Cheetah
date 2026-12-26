---
title: Finishing a match and its result
features: [match-result]
---

A match says what it came to in its **result**: who won, the scores, the laps. Simulated code fills it in as the match
goes on and then finishes the match. Once it's over every machine can still read the result, so a winner screen shows
the same thing everywhere.

:::unity
Mark one static with `[MatchResult]`. It's a struct of your own, with whatever your game needs.
:::

:::godot-csharp
Mark one static property with `[MatchResult]`. It's a struct of your own, with whatever your game needs.
:::

:::godot
Name the script's `static var`s that are the result, once, at the top of `_ready`, with `Simulated.match_result`.
:::

:::web
Mark one static with `@matchResult`. It's a type of your own, with whatever your game needs.
:::

:::unreal
Derive one `USTRUCT` from `FMatchResult`, with whatever your game needs. `Match::Result<FRaceResult>()` is the match's.
:::

```csharp unity
using System.Collections.Generic;
using PurrNet;

public struct RaceResult
{
    public PlayerID winner;
    public Dictionary<PlayerID, int> laps;
}

public struct LapDone : IEvent { }                           // your finish line raises it on the racer

public class Racer : SimulatedIdentity
{
    [MatchResult] static RaceResult result;
    public static RaceResult Result => result;               // for the winner screen

    public int lap;

    [On<LapDone>]
    void CountLap()
    {
        lap++;
        result.laps[owner] = lap;                            // the standings, as the match goes on
        if (lap < 3 || result.winner != default) return;
        result.winner = owner;
        Match.Finish();                                      // this tick is the match's last
    }
}
```

```gdscript godot file=racer.gd
class_name Racer
extends SimulatedIdentity

signal lap_done                                          # your finish line emits it on the racer

static var winner := 0
static var laps: Dictionary[int, int] = {}

var lap := 0


func _ready() -> void:
	Simulated.match_result(winner, laps)
	Simulated.on(lap_done, _count_lap)


func _count_lap() -> void:
	lap += 1
	laps[owner_id] = lap                                 # the standings, as the match goes on
	if lap < 3 or winner != 0:
		return
	winner = owner_id
	Match.finish()                                       # this tick is the match's last
```

```csharp godot-csharp
using System.Collections.Generic;

public struct RaceResult
{
    public PlayerID Winner;
    public Dictionary<PlayerID, int> Laps;
}

public struct LapDone : IEvent { }                           // your finish line raises it on the racer

public partial class Racer : SimulatedIdentity
{
    [MatchResult] static RaceResult result;
    public static RaceResult Result => result;               // for the winner screen

    public int Lap;

    [On<LapDone>]
    void CountLap()
    {
        Lap++;
        result.Laps[OwnerId] = Lap;                          // the standings, as the match goes on
        if (Lap < 3 || result.Winner != default) return;
        result.Winner = OwnerId;
        Match.Finish();                                      // this tick is the match's last
    }
}
```

```ts web file=racer.ts
import { Match, MatchEvent, matchResult, noPlayer, on, Simulated, type i32, type PlayerID } from "@purrnet/cheetah";

export type RaceResult = { winner: PlayerID; laps: Map<PlayerID, i32> };

export class LapDone extends MatchEvent { }                  // your finish line sends it to the racer

export class Racer extends Simulated {
    @matchResult static result: RaceResult = { winner: noPlayer, laps: new Map() };

    lap: i32 = 0;

    @on(LapDone) countLap() {
        this.lap++;
        Racer.result.laps.set(this.owner, this.lap);         // the standings, as the match goes on
        if (this.lap < 3 || Racer.result.winner !== noPlayer) return;
        Racer.result.winner = this.owner;
        Match.finish();                                      // this tick is the match's last
    }
}
```

```cpp unreal file=Racer.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Racer.generated.h"

USTRUCT(BlueprintType)
struct FRaceResult : public FMatchResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FPlayerID Winner;
	UPROPERTY(BlueprintReadWrite) TMap<FPlayerID, int32> Laps;
};

USTRUCT() struct FLapDone : public FMatchEvent { GENERATED_BODY() };  // Your finish line sends it to the racer

UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lap = 0;

	ON(LapDone) void CountLap()
	{
		Lap++;
		Match::Result<FRaceResult>().Laps.Add(OwnerId, Lap);     // The standings, as the match goes on
		if (Lap < 3 || Match::Result<FRaceResult>().Winner != FPlayerID()) return;
		Match::Result<FRaceResult>().Winner = OwnerId;
		Match::Finish();                                         // This tick is the match's last
	}
};
```

- **It's the match's own state.** It's predicted, corrected and the same on every machine, like any simulated field.
- **Set it in any tick.** What it holds as the last tick ends is the final result.
- **A match that never finishes** keeps the standings it had: the host left, or the room closed.
- **A game has one result.** Put everything in it that means something once the match is over: players, numbers, text,
  enums, and lists and maps of them. An object of the match is gone by then, so storing one is refused. Store its player.
- **Store facts, not rewards.** Who placed where is the match's to say. How many coins that gives is your backend's.

## The winner screen

Code outside the simulation reads the result during the match and after it, until this machine's next match starts.

```csharp unity
public class WinnerScreen : MonoBehaviour
{
    public GameObject panel;
    public UnityEngine.UI.Text line;

    void Update()
    {
        bool won = Racer.Result.winner != default;
        panel.SetActive(won);
        if (won) line.text = $"{Racer.Result.winner} wins";
    }
}
```

```gdscript godot file=winner_screen.gd
extends Label


func _process(_delta: float) -> void:
	visible = Racer.winner != 0
	text = "Player %d wins" % Racer.winner
```

```csharp godot-csharp file=WinnerScreen.cs
public partial class WinnerScreen : Label
{
    public override void _Process(double delta)
    {
        Visible = Racer.Result.Winner != default;
        Text = $"{Racer.Result.Winner} wins";
    }
}
```

```ts web file=winner-screen.ts
import { noPlayer } from "@purrnet/cheetah";
import { Racer } from "./racer.js";

// Call it each frame, after sim.frame()
export function showWinner(line: HTMLElement) {
    const winner = Racer.result.winner;
    line.hidden = winner === noPlayer;
    line.textContent = `Player ${winner} wins`;
}
```

```cpp unreal file=WinnerScreen.h
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Racer.h"
#include "WinnerScreen.generated.h"

UCLASS()
class UWinnerScreen : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> Line;

	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override
	{
		Super::NativeTick(Geometry, DeltaTime);
		const int32 Winner = Match::Result<FRaceResult>().Winner.Number;
		Line->SetText(Winner ? FText::FromString(FString::Printf(TEXT("Player %d wins"), Winner)) : FText());
	}
};
```

:::unreal
In Blueprint, both nodes are under **Cheetah > Match**, for a C++ result with `BlueprintType` or a Structure you made in the
editor:

- **Set Match Result (Race Result)** in a simulated graph sets it.
- **Get Match Result (Race Result)** reads it in any graph. In a simulated graph, wire it to **Set members in Race Result** to
  change one part and leave the rest.
:::

During the match a machine reads what it predicts, so a very close finish can show one winner for a moment and then the other.
Once the match is over the result doesn't change.

:::unity godot-csharp
To act once on the winner alone, a sound or a banner, use `View(verified: true, ...)` in the same tick
([What only this machine shows](views.md)).
:::

## The last tick

Finishing marks the current tick as the match's last. The rest of the tick still runs: later code can still count a
score or change the winner, and finishing again in that tick does nothing more. If a correction undoes a predicted finish,
the match goes on.

- **The match ends for everyone**, the host too, with the disconnect reason `Ended`.
- **Every player gets the last tick first.** With players on other machines, the host waits until each has it, a second
  at the most. A player who lost the connection before that keeps the result as they last had it.
- **For a rematch in the same session**, don't finish. Set a flag that the round is over, stop taking gameplay input and
  keep the match running while the players look at the result. Finish when you're ready to close the session.
- **Before you grant competitive rewards**, check the result yourself. A player who hosts runs the match on their own
  machine. A Consensus match can be [checked on your own server](ranked-matches.md).
- A game split across [shards](settings.md) can't finish a match this way.
