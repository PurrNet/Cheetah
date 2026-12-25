---
title: Call a native function
features: [native-functions]
---

Use a native function when you have a buffer of values to process and need the result immediately. For example,
double the heights of a terrain patch before uploading it to a mesh. The function runs on the calling thread.
You can call it before starting a match, or in a project that never starts one.

```csharp unity
using Unity.Collections;

public static class Terrain
{
    [Native]
    public static void Scale(NativeArray<float> xs)
    {
        for (int i = 0; i < xs.Length; i++)
            xs[i] *= 2f;
    }
}
```

```gdscript godot file=terrain.gd
class_name Terrain
extends SimulatedSystem

static func scale(xs: PackedFloat32Array) -> void:
    for i in range(xs.size()):
        xs[i] = xs[i] * 2.0
```

```csharp godot-csharp file=Terrain.cs
public static class Terrain
{
    [Native]
    public static void Scale(float[] xs)
    {
        for (int i = 0; i < xs.Length; i++)
            xs[i] *= 2f;
    }
}
```

```ts web file=terrain.ts
import { native, type i32 } from "@purrnet/cheetah";

export class Terrain {
    @native static scale(xs: Float32Array): void {
        for (let i: i32 = 0; i < xs.length; i++) xs[i] = xs[i]! * 2;
    }
}
```

Build the project with Cheetah, then call the function from ordinary game code. The same array contains the
new values as soon as the call returns.

```csharp unity fragment
Terrain.Scale(heights);
```

```gdscript godot file=patch.gd
extends Node

func _ready() -> void:
    var heights := PackedFloat32Array([0.25, -2.0, 3.0])
    Simulated.native(Terrain.scale, heights)
```

```csharp godot-csharp fragment
Terrain.Scale(heights);
```

```ts web fragment
const heights = new Float32Array([0.25, -2, 3]);
Terrain.scale(heights);
```

**Keep the work self-contained.** Pass in all the data it needs. You can use arithmetic, Cheetah math,
loops and indexed reads and writes. You can return a value or write many results to a buffer. You cannot
resize or keep the buffer, reach into the match, call engine objects, or wait. Out-of-range reads give the
element's zero value and out-of-range writes have no effect.

:::unity
You can use a one-dimensional managed array such as `float[]` too. Cheetah pins it during the call.
A `NativeArray<T>` must be alive and writable. Scalars and sequential structs of supported plain values can
also be passed and returned. A `[View, Native]` method still runs in the frame and can read the match.
:::

:::godot
Use a static function on a simulated script. Name it directly in `Simulated.native` so the build can find it.
Pass up to eight values of type `float`, `int`, `bool`, `PackedFloat32Array` or `PackedInt32Array`.
The return type must be explicit. Calling `Terrain.scale(heights)` alone runs GDScript.
:::

:::godot-csharp
Call the static method directly in C# so the project generator can intercept the call. If you need a delegate,
use a lambda that calls the method. Use one-dimensional arrays and plain values. Cheetah pins arrays during the call.
:::

:::web
Use `@purrnet/vite`. It loads the compiled WebAssembly when the module loads, so calls are synchronous.
Use `number` (32-bit float), `i32`, `boolean`, `Float32Array` or `Int32Array`. The page copies buffers into
WebAssembly and back, with a 64 MiB limit per call including the arguments.
:::

:::unity godot
In a web export the engine and Cheetah use separate WebAssembly memories. Calls copy buffers between them.
Wait for the game program to load before calling a native function.
:::

**Batch your work.** One call over the whole array gives the compiler a loop it can sometimes vectorize.
In an optimized build the compiler decides whether SIMD is safe and worthwhile for the target. For long work that can finish
later, use a [worker](workers.md).

The compiled build is required, including in the editor. If a method is missing or the argument layout has
changed, rebuild the Cheetah project. The call reports an error instead of silently switching to host math.
