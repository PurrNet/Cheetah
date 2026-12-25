// Copied into Identities.Game only for the benchmark. Also measure NativeTerrain.Scale
// (identical math through a helper) and NativeTerrain.Build (the owned-input worker).
using PurrNet.Cheetah;
using Unity.Collections;

namespace Identities
{
    public static class Kernels
    {
        [Native] public static void Affine(NativeArray<float> xs, float factor)
        {
            for (int i = 0; i < xs.Length; i++)
                xs[i] = xs[i] * factor + 1f;
        }

        [Native] public static void Integrate(NativeArray<float> xs, NativeArray<float> speed, float dt)
        {
            for (int i = 0; i < xs.Length; i++)
                xs[i] = xs[i] + speed[i] * dt;
        }

        // A separate contract. This version skips the entire update if the lengths differ.
        [Native] public static void Guarded(NativeArray<float> xs, NativeArray<float> speed, float dt)
        {
            if (xs.Length != speed.Length) return;
            for (int i = 0; i < xs.Length; i++)
                xs[i] = xs[i] + speed[i] * dt;
        }

        [Native] public static void Iterate(NativeArray<float> xs, float rate)
        {
            for (int i = 0; i < xs.Length; i++)
            {
                float x = xs[i];
                for (int step = 0; step < 8; step++)
                    x = (rate * x) * (1f - x);
                xs[i] = x;
            }
        }

        [Native] public static float Energy(NativeArray<float> xs)
        {
            float sum = 0f;
            for (int i = 0; i < xs.Length; i++)
                sum += xs[i] * xs[i];
            return sum;
        }
    }
}
