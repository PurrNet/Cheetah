<!-- Written by the framework's docs tool from its shared page native-functions.md: edit that page and write it again, not this file. -->

# Call a native function

Use a native function when you have a buffer of values to process and need the result immediately. For example,
double the heights of a terrain patch before uploading it to a mesh. The function runs on the calling thread.
You can call it before starting a match, or in a project that never starts one.

```csharp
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

Build the project with Cheetah, then call the function from ordinary game code. The same array contains the
new values as soon as the call returns.

```csharp
Terrain.Scale(heights);
```

**Keep the work self-contained.** Pass in all the data it needs. You can use arithmetic, Cheetah math,
loops and indexed reads and writes. You can return a value or write many results to a buffer. You cannot
resize or keep the buffer, reach into the match, call engine objects, or wait. Out-of-range reads give the
element's zero value and out-of-range writes have no effect.

You can use a one-dimensional managed array such as `float[]` too. Cheetah pins it during the call.
A `NativeArray<T>` must be alive and writable. Scalars and sequential structs of supported plain values can
also be passed and returned. A `[View, Native]` method still runs in the frame and can read the match.

In a web export the engine and Cheetah use separate WebAssembly memories. Calls copy buffers between them.
Wait for the game program to load before calling a native function.

**Batch your work.** One call over the whole array gives the compiler a loop it can sometimes vectorize.
In an optimized build the compiler decides whether SIMD is safe and worthwhile for the target. For long work that can finish
later, use a [worker](workers.md).

The compiled build is required, including in the editor. If a method is missing or the argument layout has
changed, rebuild the Cheetah project. The call reports an error instead of silently switching to host math.
