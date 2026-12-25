<!-- Written by the framework's docs tool from its shared page native-functions.md: edit that page and write it again, not this file. -->

# Call a native function

Use a native function when you have a buffer of values to process and need the result immediately. For example,
double the heights of a terrain patch before uploading it to a mesh. The function runs on the calling thread.
You can call it before starting a match, or in a project that never starts one.

```ts
import { native, type i32 } from "@purrnet/cheetah";

export class Terrain {
    @native static scale(xs: Float32Array): void {
        for (let i: i32 = 0; i < xs.length; i++) xs[i] = xs[i]! * 2;
    }
}
```

Build the project with Cheetah, then call the function from ordinary game code. The same array contains the
new values as soon as the call returns.

```ts
const heights = new Float32Array([0.25, -2, 3]);
Terrain.scale(heights);
```

**Keep the work self-contained.** Pass in all the data it needs. You can use arithmetic, Cheetah math,
loops and indexed reads and writes. You can return a value or write many results to a buffer. You cannot
resize or keep the buffer, reach into the match, call engine objects, or wait. Out-of-range reads give the
element's zero value and out-of-range writes have no effect.

Use `@purrnet/vite`. It loads the compiled WebAssembly when the module loads, so calls are synchronous.
Use `number` (32-bit float), `i32`, `boolean`, `Float32Array` or `Int32Array`. The page copies buffers into
WebAssembly and back, with a 64 MiB limit per call including the arguments.

**Batch your work.** One call over the whole array gives the compiler a loop it can sometimes vectorize.
In an optimized build the compiler decides whether SIMD is safe and worthwhile for the target. For long work that can finish
later, use a [worker](workers.md).

The compiled build is required, including in the editor. If a method is missing or the argument layout has
changed, rebuild the Cheetah project. The call reports an error instead of silently switching to host math.
