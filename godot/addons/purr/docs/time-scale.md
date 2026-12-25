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

## Pausing, slow motion and reading the clock

A pause or slow-motion button sends a command so every machine changes the scale on the same tick. Every member of the
clock reads the same whether or not the game ever changes the scale, and a game that never does pays nothing for it.

**Physics steps are whole.** At half speed the physics step runs every other tick, a full step long. Code that belongs to
the step, such as a touch handler, reads that full length as the delta. Everything else runs every tick with the scaled
one, and a helper called from both reads its caller's.

```gdscript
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

## Clock members

Every engine has the same ten members on `Match`, in its own casing.

`Match.time_since_level_load`, the match's time since its scene last changed, is in [Scene loads](scene-loads.md).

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

To end the match for everyone, see [Finishing a match and its result](match-result.md).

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

- **A tick function's `delta`** (`func _move(delta: float)`) is `Match.delta_time`: the tick's length times the scale,
  `0` while paused. Move by it as you would by Godot's `delta`, and the move follows slow motion and pausing.
