# `C05_determinism_math` — Cross-Frontend Determinism Conformance Fixture

Canonical behavioral conformance fixture for [`C05_determinism_math`], proving bit-identical deterministic math and PRNG simulation across Purr (`reference.purr`), Unity C# (`C05.cs` + `C05RandomProbe.cs`), Godot C# (`C05Godot.cs` + `C05GodotRandomProbe.cs`), Godot GDScript (`c05.gd` + `c05_random_probe.gd`), Web TypeScript (`c05.ts`), and Unreal C++ (`C05.h`).

## Simulation contract

- **Tick rate:** `60` Hz (`dt = 1 / 60`)
- **Fixed seed:** `12345` (`--seed 12345` for Purr's match `Random`, plus initial `C05Orbiter.rng = 12345`)
- **Horizon:** `120` ticks (2 seconds of simulated time)

### 1. `C05Orbiter` (`reference.purr` and every frontend; Unreal's is `AC05Orbiter`)

Initial `Transform.localPosition = (1.5, 0.25, -0.75)` and fields in identical declaration order:

| Field | Type | Default |
|---|---|---|
| `velocity` | `float3` / `Vector3` / `Vec3` | `(0.5, 1.25, -0.5)` |
| `phase` | `float` / `number` | `0.25` |
| `energy` | `float` / `number` | `1.0` |
| `rng` | `int` / `i32` | `12345` |
| `ticks` | `int` / `i32` | `0` |

Each tick (`C05Orbiter_Tick`) advances:
- Wrapping 32-bit LCG: `rng = rng * 1103515245 + 12345`, `rollBits = (rng >> 8) & 65535`, `roll = float(rollBits) / 65536.0`
- Transcendental + vector math: `sin`, `cos`, `atan2`, `sqrt`, `abs`, `normalize`, `dot`, `length`, `min`/`max` clamp, and `lerp`
- Position integration (`Transform.localPosition`) and clamped `energy`

### 2. `C05RandomProbe` (`reference.purr` and every frontend; Unreal's is `AC05RandomProbe`)

Exercises Purr's built-in match `Random` (`Random.NextFloat()` in Purr, `UnityEngine.Random.value` in Unity C#, `GD.Randf()` in Godot C#, `randf()` in GDScript, `Math.random()` in TypeScript, `Match::FRand()` in Unreal C++) inside `system C05RandomProbe_Tick` with `--seed 12345`.

## How `worldHash` works across frontends

Purr's `purr_world_hash(w)` (`compiler/src/codegen.c`) hashes `purr_identity_clock`, non-local singletons, lifecycle occurrences, entity slots/birth keys (`w->entities`), every non-local archetype table's raw column bytes, commands, tasks, inputs, and heap. Component names are not hashed directly, **but**:

1. **Archetype & singleton parity**: All entities must carry the exact same component set (`(C05Orbiter, Transform)` and `(C05RandomProbe, Transform)`) and no extra singletons.
2. **Causal entity identity & `Random` roll site parity**: Spawn handlers hash their C name (`C05Orbiter_Setup`) into entity causal keys, and `Random.NextFloat()` hashes the rolling system's C name (`C05RandomProbe_Tick`) into `roll_site`. Using the same class name, setup handler name, and `Tick` method name across `reference.purr`, `C05.cs`, `C05Godot.cs`, and `c05.ts` makes their raw engine `purr_world_hash(w)` **bit-for-bit identical**.

## Lowering parity & documented frontend differences

| Aspect | Reference (`.purr`) | Unity (`C05.cs`) | Godot C# (`C05Godot.cs`) | Web (`c05.ts`) | Godot (`c05.gd`) |
|---|---|---|---|---|---|
| `C05Orbiter` math (`sin`, `cos`, `atan2`, `sqrt`, `normalize`, `dot`, `length`, `clamp`, `lerp`) | Native `Math.*` | `Unity.Mathematics.math.*` lowers 1-to-1 to `Math.*` | `Godot.Mathf.*` + `Godot.Vector3.*` lowers 1-to-1 to `Math.*` | `Math.*` + `Vec3.*` lowers 1-to-1 to `Math.*` | GDScript `sin`/`cos`/`atan2`/`sqrt`/`minf`/`maxf` + `Vector3.*` lowers 1-to-1 to `Math.*` |
| `normalize` subtlety | `Math.Normalize(v)` (`purr_rsqrt_f(dot) * v`) | Uses `math.normalize(v)` (`Math.Normalize`). Note: `UnityEngine.Vector3.normalized` lowers to `UnityVector3Normalized` (`v / Math.Length(v)`), which can differ by 1 ULP. | `v.Normalized()` -> `Math.Normalize(v)` | `v.normalized()` -> `Math.Normalize(v)` | `v.normalized()` -> `Math.Normalize(v)` |
| `clamp` subtlety | `Math.Max(lo, Math.Min(hi, x))` (same order as `purr_clamp_f`) | `math.max(lo, math.min(hi, x))` | `Mathf.Max(lo, Mathf.Min(hi, x))` | `Math.max(lo, Math.min(hi, x))` (JS `Math` has no `clamp`) | `maxf(lo, minf(hi, x))` |
| Built-in match `Random` (`Random.NextFloat()`) | Supported (`C05RandomProbe`) | Supported via `UnityEngine.Random.value` (`C05RandomProbe`) | Supported via `GD.Randf()` (`C05RandomProbe`) | Supported via `Math.random()` (`C05RandomProbe`) | Supported via `randf()` (`c05_random_probe.gd`, lowered to `Random.NextFloat()`). |
| Raw engine `worldHash` parity | Matches `unity`, `godot-csharp` & `web` bit-for-bit | Matches `reference`, `godot-csharp` & `web` bit-for-bit | Matches `reference`, `unity` & `web` bit-for-bit | Matches `reference`, `unity` & `godot-csharp` bit-for-bit | **Schema & spawner difference**: `PurrLower` injects `component GodotSource { int node; }` on scene nodes, `singleton GodotBuilt`, and names its scene spawner `FillMain` instead of `C05Orbiter_Setup`, so raw engine `worldHash` differs. Bit-exact `C05Orbiter` and `C05RandomProbe` parity is verified via `C05_determinism_math:orbiter_state` and `C05_determinism_math:random_probe_state` (`Math.AsInt` FNV-1a digests, with only the spawner name aligned to `C05Orbiter_Setup` in the temporary probe copy so per-entity `Random` hashes the same causal entity key). |

**Unreal (`C05.h`)**: `FMath::*`, `FVector::GetSafeNormal`, `Size`, `DotProduct` and `FMath::Lerp` lower 1-to-1 to `Math.*`,
and `Match::FRand()` to `Random.NextFloat()`. Its raw `worldHash` differs: Unreal's classes are named `A<Name>` and every
Actor has the `ASimulatedActor` component. Parity is verified as Godot's is, by the two state digests, with only the `A`
taken off the names in the temporary probe copy so that `Random` hashes the same rolling system. The runner places the two
Actors as the editor writes a level's.

## Running

The default smoke check uses available tools. With `--compare`, all five frontends and the reference must
run. Build the Web packages first and use an installed checkout toolchain. Each tick from 1 through
`--ticks` must be present in the match recording and in both state probes. The runner reports the first
divergent tick for each stream. The saved records contain the final hashes and the run's success flag.
The GDScript harness registers only the three lowering scripts in its temporary project's class cache,
avoiding an editor import for a script-only test.

The [shared lowering helpers](../lower.mjs) invoke both C# hosts, the TypeScript frontend,
Godot's `PurrLower` and Unreal's `purr unreal` (which needs `--purr`). C05 supplies its own scene instances. For a single class spawned by a test harness,
`lowerAll(workDir, fixtureDir, godotBin, purrBin, name)` uses `<Name>.cs` for both C# hosts, `<Name>.h` (a class
`A<Name>`) for Unreal and the lowercase `<name>.ts` and `<name>.gd` for the other hosts. Use a fresh work directory for each fixture.
It returns all five generated programs or throws if any lowering or its main scene is missing.

```sh
# Fixture & structural check + auto-detected local tools (Godot, built purr/purrc, web vite)
node tests/conformance/c05/run_c05.mjs

# Include Unity C# lowering via dotnet (builds purr-cs into a temp directory)
node tests/conformance/c05/run_c05.mjs --dotnet

# Full end-to-end execution, PURR_CONFORMANCE emission, and compareReports check
node tests/conformance/c05/run_c05.mjs --dotnet \
  --purr build/purr-install/bin/purr \
  --purrc build/sanitize/bin/purrc \
  --godot "C:\Godot\Godot_v4.7.2-stable_win64_console.exe" \
  --compare --report c05_report.json

# Verify saved report with the shared conformance comparator
node tools/conformance.mjs --compare c05_report.json
```
