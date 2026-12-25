<!-- Written by the framework's docs tool from its shared page time-scale.md: edit that page and write it again, not this file. -->

# The match clock, pausing and slow motion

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

**Unity's own `Time.timeScale` is a separate value.** In plain scripts and `[View]` methods it stays this machine's
alone; the match never reads or writes it. Using `UnityEngine.Time.*` in simulated code is refused (`PCS0588`), with
a quick fix that rewrites it to `Match.*`.

## Pausing, slow motion and reading the clock

A pause or slow-motion button sends a command so every machine changes the scale on the same tick. Every member of the
clock reads the same whether or not the game ever changes the scale, and a game that never does pays nothing for it.

**Physics steps are whole.** At half speed the physics step runs every other tick, a full step long. Code that belongs to
the step, such as a touch handler, reads that full length as the delta. Everything else runs every tick with the scaled
one, and a helper called from both reads its caller's.

```csharp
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

## Clock members

Every engine has the same ten members on `Match`, in its own casing.

`Match.timeSinceLevelLoad`, the match's time since its scene last changed, is in [Scene loads](scene-loads.md).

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

To end the match for everyone, see [Finishing a match and its result](match-result.md).

## A pause menu

For everyone: any player presses Escape, the match stops on every machine, and each shows the panel. A simulated script
in the scene holds the pause, and a plain one is the menu:

```csharp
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

Keep `PauseMenu` outside the panel, so it runs while the panel is hidden. What moves by `Match.deltaTime` stops, and so
does physics. Key presses still arrive: leave out what a player shouldn't do while paused with
`if (Match.timeScale == 0f) return;`, in a `[Simulate]` method and in the handlers of input callbacks. To let only some
players pause, compare `sender` in the command.

A menu of one player's own (settings, a chat box) leaves the match alone. Turn that player's game controls off while it
is open, in the plain script that opens it: `controls.Player.Disable()`, then `controls.Player.Enable()`. Simulated code
reads their keys as let go, and the match goes on around them.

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

- **`WaitForSecondsRealtime`** waits the ticks' own time, through a pause (see [Coroutines](coroutines.md)).
- **Unity's own scale**: animations, particles, audio and plain `Update` scripts follow Unity's `Time.timeScale`, not
  the match's. Copy `Match.timeScale` in a `[View, Native]` into a `[Local]` field if you want plain Unity code to
  mirror it.
