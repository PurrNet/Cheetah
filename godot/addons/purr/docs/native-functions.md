<!-- Written by the framework's docs tool from its shared page native-functions.md: edit that page and write it again, not this file. -->

# Call a native function

Use a native function when you have a buffer of values to process and need the result immediately. For example,
double the heights of a terrain patch before uploading it to a mesh. The function runs on the calling thread.
You can call it before starting a match, or in a project that never starts one.

```gdscript
class_name Terrain
extends SimulatedSystem

static func scale(xs: PackedFloat32Array) -> void:
    for i in range(xs.size()):
        xs[i] = xs[i] * 2.0
```

Build the project with Cheetah, then call the function from ordinary game code. The same array contains the
new values as soon as the call returns.

```gdscript
extends Node

func _ready() -> void:
    var heights := PackedFloat32Array([0.25, -2.0, 3.0])
    Simulated.native(Terrain.scale, heights)
```

**Keep the work self-contained.** Pass in all the data it needs. You can use arithmetic, Cheetah math,
loops and indexed reads and writes. You can return a value or write many results to a buffer. You cannot
resize or keep the buffer, reach into the match, call engine objects, or wait. Out-of-range reads give the
element's zero value and out-of-range writes have no effect.

Use a static function on a simulated script. Name it directly in `Simulated.native` so the build can find it.
Pass up to eight values of type `float`, `int`, `bool`, `PackedFloat32Array` or `PackedInt32Array`.
The return type must be explicit. Calling `Terrain.scale(heights)` alone runs GDScript.

In a web export the engine and Cheetah use separate WebAssembly memories. Calls copy buffers between them.
Wait for the game program to load before calling a native function.

**Batch your work.** One call over the whole array gives the compiler a loop it can sometimes vectorize.
In an optimized build the compiler decides whether SIMD is safe and worthwhile for the target. For long work that can finish
later, use a [worker](workers.md).

The compiled build is required, including in the editor. If a method is missing or the argument layout has
changed, rebuild the Cheetah project. The call reports an error instead of silently switching to host math.
