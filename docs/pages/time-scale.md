---
title: The match clock, pausing and slow motion
features: [simulated-classes, tick-scheduling]
---

Simulated code reads the **match's own clock** on `Match`: every machine sees the same tick, the same tick length,
and the same match time. Setting the match's time scale to `0` pauses the match on every machine, `1` resumes it,
and a value between `0` and `1` slows it down. Like any simulated field, the match's scale is rolled back and
replayed with the match, kept in snapshots, and checked every tick.

**A stalled host can lose match time.** The server runs at most eight ticks per update, including
in solo play. At 60 ticks per second, a 600 ms stall makes about 36 ticks due. The host can run
eight and discard the remaining 28 ticks of elapsed time. If only a guest stalls, the host keeps
running and the guest can catch up. Measure movement against match ticks when testing a stall.

A guest may have predicted movement past the pause tick. Its displayed position can ease back
toward the paused position over several frames. Check the simulated position at confirmed ticks
to test whether motion stopped. Measure the displayed position separately to test smoothing.

:::unity
**Unity's own `Time.timeScale` is a separate value.** In plain scripts and `[View]` methods it stays this machine's
alone; the match never reads or writes it. Using `UnityEngine.Time.*` in simulated code is refused (`PCS0588`), with
a quick fix that rewrites it to `Match.*`.
:::

:::godot-csharp
**Godot's `Godot.Time` is this machine's wall clock.** Using `Godot.Time.*` in simulated code is refused (`PCS0588`):
read `Match.*` instead.
:::

:::unreal
**Unreal's own time dilation is a separate value.** `SetGlobalTimeDilation` and `SetGamePaused` change this machine's Unreal
alone, and the match never reads them. In simulated code they and `GetWorldDeltaSeconds` are refused (`PUE0002`): the error
says which `Match::` call to write.
:::

## Pausing, slow motion and reading the clock

A pause or slow-motion button sends a command so every machine changes the scale on the same tick. Every member of the
clock reads the same whether or not the game ever changes the scale, and a game that never does pays nothing for it.

**Physics steps are whole.** At half speed the physics step runs every other tick, a full step long. Code that belongs to
the step, such as a touch handler, reads that full length as the delta. Everything else runs every tick with the scaled
one, and a helper called from both reads its caller's.

```csharp unity
using PurrNet;

public class MatchClock : SimulatedIdentity
{
    public float step, fixedStep, now, fixedNow, unscaledStep, unscaledNow, rawDt, rawT;
    public float scale = 1f;
    public int ticks;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0f;

    [Command]
    public void Slow([Sender] PlayerID sender = default) => Match.timeScale = 0.5f;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1f;

    [Simulate]
    void Sample()
    {
        step = Match.deltaTime;
        fixedStep = Match.fixedDeltaTime;
        now = Match.time;
        fixedNow = Match.fixedTime;
        unscaledStep = Match.unscaledDeltaTime;
        unscaledNow = Match.unscaledTime;
        scale = Match.timeScale;
        ticks = Match.tick;
        rawDt = Match.dt;
        rawT = Match.t;
    }
}
```

```gdscript godot file=match_clock.gd
class_name MatchClock
extends SimulatedIdentity

var step := 0.0
var fixed_step := 0.0
var now := 0.0
var fixed_now := 0.0
var unscaled_step := 0.0
var unscaled_now := 0.0
var clock_scale := 1.0
var ticks := 0
var raw_dt := 0.0
var raw_t := 0.0


func _ready() -> void:
	Simulated.on(tick, _sample)
	Simulated.command(pause).with_sender()
	Simulated.command(slow).with_sender()
	Simulated.command(resume).with_sender()


func pause(_sender: int) -> void:
	Match.time_scale = 0.0


func slow(_sender: int) -> void:
	Match.time_scale = 0.5


func resume(_sender: int) -> void:
	Match.time_scale = 1.0


func _sample(_delta: float) -> void:
	step = Match.delta_time
	fixed_step = Match.fixed_delta_time
	now = Match.time
	fixed_now = Match.fixed_time
	unscaled_step = Match.unscaled_delta_time
	unscaled_now = Match.unscaled_time
	clock_scale = Match.time_scale
	ticks = Match.tick
	raw_dt = Match.dt
	raw_t = Match.t
```

```csharp godot-csharp file=MatchClock.cs
public partial class MatchClock : SimulatedIdentity
{
    public float Step, FixedStep, Now, FixedNow, UnscaledStep, UnscaledNow, RawDt, RawT;
    public float Scale = 1f;
    public int Ticks;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.TimeScale = 0f;

    [Command]
    public void Slow([Sender] PlayerID sender = default) => Match.TimeScale = 0.5f;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.TimeScale = 1f;

    [Simulate]
    void Sample()
    {
        Step = Match.DeltaTime;
        FixedStep = Match.FixedDeltaTime;
        Now = Match.Time;
        FixedNow = Match.FixedTime;
        UnscaledStep = Match.UnscaledDeltaTime;
        UnscaledNow = Match.UnscaledTime;
        Scale = Match.TimeScale;
        Ticks = Match.Tick;
        RawDt = Match.Dt;
        RawT = Match.T;
    }
}
```

```ts web
import { command, Match, simulate, Simulated, type i32, type Sender } from "@purrnet/cheetah";

export class MatchClock extends Simulated {
    step = 0;
    fixedStep = 0;
    now = 0;
    fixedNow = 0;
    unscaledStep = 0;
    unscaledNow = 0;
    scale = 1;
    ticks: i32 = 0;
    rawDt = 0;
    rawT = 0;

    @command pause(_sender: Sender) { Match.timeScale = 0; }
    @command slow(_sender: Sender) { Match.timeScale = 0.5; }
    @command resume(_sender: Sender) { Match.timeScale = 1; }

    @simulate sample() {
        this.step = Match.deltaTime;
        this.fixedStep = Match.fixedDeltaTime;
        this.now = Match.time;
        this.fixedNow = Match.fixedTime;
        this.unscaledStep = Match.unscaledDeltaTime;
        this.unscaledNow = Match.unscaledTime;
        this.scale = Match.timeScale;
        this.ticks = Match.tick;
        this.rawDt = Match.dt;
        this.rawT = Match.t;
    }
}
```

```cpp unreal file=MatchClock.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "MatchClock.generated.h"

UCLASS()
class AMatchClock : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Step = 0;
	UPROPERTY() float FixedStep = 0;
	UPROPERTY() float Now = 0;
	UPROPERTY() float FixedNow = 0;
	UPROPERTY() float UnscaledStep = 0;
	UPROPERTY() float UnscaledNow = 0;
	UPROPERTY() float RawDt = 0;
	UPROPERTY() float RawT = 0;
	UPROPERTY() float Scale = 1;
	UPROPERTY() int32 Ticks = 0;

	COMMAND(WithSender) void Pause(FPlayerID Sender) { Match::SetTimeScale(0); }
	COMMAND(WithSender) void Slow(FPlayerID Sender) { Match::SetTimeScale(0.5f); }
	COMMAND(WithSender) void Resume(FPlayerID Sender) { Match::SetTimeScale(1); }

	SIMULATE() void Sample()
	{
		Step = Match::DeltaTime();
		FixedStep = Match::FixedDeltaTime();
		Now = Match::Time();
		FixedNow = Match::FixedTime();
		UnscaledStep = Match::UnscaledDeltaTime();
		UnscaledNow = Match::UnscaledTime();
		Scale = Match::TimeScale();
		Ticks = Match::Tick();
		RawDt = Match::Dt();
		RawT = Match::T();
	}
};
```

## Clock members

Every engine has the same ten members on `Match`, in its own casing.

:::unity
`Match.timeSinceLevelLoad`, the match's time since its scene last changed, is in [Scene loads](scene-loads.md).
:::

:::godot
`Match.time_since_level_load`, the match's time since its scene last changed, is in [Scene loads](scene-loads.md).
:::

:::godot-csharp
`Match.TimeSinceLevelLoad`, the match's time since its scene last changed, is in [Scene loads](scene-loads.md).
:::

:::unreal
`Match::TimeSinceLevelLoad()`, the match's time since its level last changed, is in [Scene loads](scene-loads.md).
:::

:::unity web
| Member | Type | Meaning |
|---|---|---|
| `Match.deltaTime` | `float` / `f32` | Tick length times `Match.timeScale` (0 while paused; whole step length in physics touch handlers and Unity's `FixedUpdate`) |
| `Match.fixedDeltaTime` | `float` / `f32` | Length of a tick (and fixed step) in seconds, whatever `Match.timeScale` is |
| `Match.time` | `float` / `f32` | Match time in seconds, scaled by `Match.timeScale` (`fixedTime` on the fixed side) |
| `Match.fixedTime` | `float` / `f32` | Match time at the last fixed step in seconds |
| `Match.unscaledDeltaTime` | `float` / `f32` | Unscaled tick length in seconds |
| `Match.unscaledTime` | `float` / `f32` | Unscaled match time in seconds |
| `Match.timeScale` | `float` / `f32` | The match's time scale (get/set; `0` pauses, `1` is full speed, `0..1` slows; `1` when never set) |
| `Match.tick` | `int` / `i32` | Current tick number, counting from `0` |
| `Match.dt` | `float` / `f32` | Raw length of a tick in seconds (unscaled) |
| `Match.t` | `float` / `f32` | Raw seconds since the match started (unscaled) |
:::

:::godot
| Member | Type | Meaning |
|---|---|---|
| `Match.delta_time` | `float` | Tick length times `Match.time_scale` (0 while paused; whole step length in physics touch handlers) |
| `Match.fixed_delta_time` | `float` | Length of a tick (and fixed step) in seconds, whatever `Match.time_scale` is |
| `Match.time` | `float` | Match time in seconds, scaled by `Match.time_scale` (`fixed_time` in physics touch handlers) |
| `Match.fixed_time` | `float` | Match time at the last fixed step in seconds |
| `Match.unscaled_delta_time` | `float` | Unscaled tick length in seconds |
| `Match.unscaled_time` | `float` | Unscaled match time in seconds |
| `Match.time_scale` | `float` | The match's time scale (get/set; `0` pauses, `1` is full speed, `0..1` slows; `1` when never set) |
| `Match.tick` | `int` | Current tick number, counting from `0` |
| `Match.dt` | `float` | Raw length of a tick in seconds (unscaled) |
| `Match.t` | `float` | Raw seconds since the match started (unscaled) |
:::

:::godot-csharp
| Member | Type | Meaning |
|---|---|---|
| `Match.DeltaTime` | `float` | Tick length times `Match.TimeScale` (0 while paused; whole step length in physics touch handlers and `FixedUpdate`) |
| `Match.FixedDeltaTime` | `float` | Length of a tick (and fixed step) in seconds, whatever `Match.TimeScale` is |
| `Match.Time` | `float` | Match time in seconds, scaled by `Match.TimeScale` (`FixedTime` on the fixed side) |
| `Match.FixedTime` | `float` | Match time at the last fixed step in seconds |
| `Match.UnscaledDeltaTime` | `float` | Unscaled tick length in seconds |
| `Match.UnscaledTime` | `float` | Unscaled match time in seconds |
| `Match.TimeScale` | `float` | The match's time scale (get/set; `0` pauses, `1` is full speed, `0..1` slows; `1` when never set) |
| `Match.Tick` | `int` | Current tick number, counting from `0` |
| `Match.Dt` | `float` | Raw length of a tick in seconds (unscaled) |
| `Match.T` | `float` | Raw seconds since the match started (unscaled) |
:::

:::unreal
| Member | Type | Meaning |
|---|---|---|
| `Match::DeltaTime()` | `float` | Tick length times the time scale (0 while paused; whole step length in physics touch handlers) |
| `Match::FixedDeltaTime()` | `float` | Length of a tick (and fixed step) in seconds, whatever the time scale is |
| `Match::Time()` | `float` | Match time in seconds, scaled by the time scale (`FixedTime()` in physics touch handlers) |
| `Match::FixedTime()` | `float` | Match time at the last fixed step in seconds |
| `Match::UnscaledDeltaTime()` | `float` | Unscaled tick length in seconds |
| `Match::UnscaledTime()` | `float` | Unscaled match time in seconds |
| `Match::TimeScale()`, `Match::SetTimeScale(Scale)` | `float` | The match's time scale (`0` pauses, `1` is full speed, `0..1` slows; `1` when never set) |
| `Match::Tick()` | `int32` | Current tick number, counting from `0` |
| `Match::Dt()` | `float` | Raw length of a tick in seconds (unscaled) |
| `Match::T()` | `float` | Raw seconds since the match started (unscaled) |

In Blueprint they are the nodes under **Cheetah > Match**: **Match Delta Time**, **Match Set Time Scale** and the others.
`Dt` and `T` are the C++ names alone.
:::

To end the match for everyone, see [Finishing a match and its result](match-result.md).

:::unity
## A pause menu

For everyone: any player presses Escape, the match stops on every machine, and each shows the panel. A simulated script
in the scene holds the pause, and a plain one is the menu:

```csharp unity project=pause
using PurrNet;

public class MatchPause : SimulatedIdentity
{
    public bool paused;

    [Command]
    public void SetPaused(bool pause, [Sender] PlayerID sender = default)
    {
        paused = pause;
        Match.timeScale = pause ? 0f : 1f;
    }
}
```

```csharp unity support file=PauseMenu.cs project=pause
using UnityEngine.InputSystem;

public class PauseMenu : MonoBehaviour
{
    public MatchPause match;
    public GameObject panel;

    void Update()
    {
        if (Keyboard.current.escapeKey.wasPressedThisFrame) match.SetPaused(!match.paused);
        if (panel.activeSelf != match.paused) panel.SetActive(match.paused);
    }

    public void Resume() => match.SetPaused(false);     // the panel's Resume button
}
```

Keep `PauseMenu` outside the panel, so it runs while the panel is hidden. What moves by `Match.deltaTime` stops, and so
does physics. Key presses still arrive: leave out what a player shouldn't do while paused with
`if (Match.timeScale == 0f) return;`, in a `[Simulate]` method and in the handlers of input callbacks. To let only some
players pause, compare `sender` in the command.

A menu of one player's own (settings, a chat box) leaves the match alone. Turn that player's game controls off while it
is open, in the plain script that opens it: `controls.Player.Disable()`, then `controls.Player.Enable()`. Simulated code
reads their keys as let go, and the match goes on around them.
:::

:::unreal
## A pause menu

For everyone: any player presses Escape, the match stops on every machine, and each shows the panel. A simulated Actor in the
level holds the pause:

```cpp unreal file=MatchPause.h project=pause
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "MatchPause.generated.h"

UCLASS()
class AMatchPause : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadOnly) bool bPaused = false;

	COMMAND(WithSender) void SetPaused(FPlayerID Sender, bool bPause)
	{
		bPaused = bPause;
		Match::SetTimeScale(bPause ? 0 : 1);
	}
};
```

The menu is this machine's own. Use this class as the level's Player Controller:

```cpp unreal file=PausePlayer.h project=pause
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "MatchPause.h"
#include "PausePlayer.generated.h"

UCLASS()
class APausePlayer : public APlayerController
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly) TSubclassOf<UUserWidget> PanelClass;
	UPROPERTY() TObjectPtr<UUserWidget> Panel;
	UPROPERTY() TObjectPtr<AMatchPause> Held;

public:
	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		for (TActorIterator<AMatchPause> It(GetWorld()); It; ++It) Held = *It;
		Panel = CreateWidget(this, PanelClass);
	}

	virtual void Tick(float DeltaSeconds) override
	{
		Super::Tick(DeltaSeconds);
		if (!Held || !Panel) return;
		if (WasInputKeyJustPressed(EKeys::Escape)) Held->SendCommand<&AMatchPause::SetPaused>(!Held->bPaused);
		if (Held->bPaused == Panel->IsInViewport()) return;
		if (Held->bPaused) Panel->AddToViewport();
		else Panel->RemoveFromParent();
		SetShowMouseCursor(Held->bPaused);
	}

	UFUNCTION(BlueprintCallable) void Resume() { Held->SendCommand<&AMatchPause::SetPaused>(false); }    // the panel's Resume button
};
```

Escape ends Play in the editor: choose another key there, or change the editor's in **Editor Preferences > Keyboard Shortcuts >
Stop**. What moves by `Match::DeltaTime()` stops, and so does physics. Key presses still arrive: leave out what a player
shouldn't do while paused with `if (Match::TimeScale() == 0) return;`, in a `SIMULATE()` method. To let only some players
pause, compare `Sender` in the command.
:::

## Rules and limits

- **Zero cost when unused**: a game whose simulated code never sets the time scale allocates no clock state and runs no
  fixed-step check. The scaled, unscaled and fixed clocks read the same there.
- **Range `0` to `1`**: negative values, `NaN`, and values above `1` written as constants are refused at build time;
  runtime values below `0`, `NaN`, or above `100` keep the previous scale, and values above `1` are clamped to `1` for
  now (faster than `1` would run more than one fixed physics step per tick).
- **Physics and waits**: while paused (`0`), per-tick methods still run with a `0` scaled delta, commands and events
  still arrive (so a command can resume the match), the physics step is held, and timed waits pause until resumed.
  An integer countdown that subtracts one each tick keeps counting. For a lift carrying two crates,
  handle resume and reset first, then return if the scale is zero before decrementing the lift timer
  or moving either crate. Apply the same guard to any crate that moves in its own tick method.
- **Real seconds while slowed**: to time something in seconds the scale doesn't stretch (slow motion that lasts three
  seconds), add up the unscaled delta (`unscaledDeltaTime`, `unscaled_delta_time`, `UnscaledDeltaTime`) or compare the
  unscaled time.

:::godot
- **A tick function's `delta`** (`func _move(delta: float)`) is `Match.delta_time`: the tick's length times the scale,
  `0` while paused. Move by it as you would by Godot's `delta`, and the move follows slow motion and pausing.
:::

:::unity
- **`WaitForSecondsRealtime`** waits the ticks' own time, through a pause (see [Coroutines](coroutines.md)).
- **Unity's own scale**: animations, particles, audio and plain `Update` scripts follow Unity's `Time.timeScale`, not
  the match's. Copy `Match.timeScale` in a `[View, Native]` into a `[Local]` field if you want plain Unity code to
  mirror it.
:::

:::unreal
- **`co_await Match::Wait(Seconds)`, Delay and timers** count the match's scaled time, so a pause holds them.
  `co_await Match::NextTick()` doesn't wait for it.
- **Unreal's own time**: animations, particles, sound and `Tick` go on while the match is paused. Read `Match::TimeScale()` in
  a simulated method and keep it in a field if they should follow it.
:::
