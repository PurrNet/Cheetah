// Run by unity/tests/native-burst.mjs in a disposable copy of Identities, never in the player's game.
#if UNITY_EDITOR
using System;
using System.Collections;
using System.Globalization;
using System.IO;
using PurrNet.Cheetah.Unity;
using NUnit.Framework;
using Unity.Burst;
using Unity.Collections;
using Unity.Collections.LowLevel.Unsafe;
using Unity.Jobs;
using Unity.Mathematics;
using UnityEngine;
using UnityEngine.TestTools;
using Stopwatch = System.Diagnostics.Stopwatch;

namespace Identities.Tests
{
    [BurstCompile]
    public static unsafe class Compiled
    {
        // Covers the direct-call IL postprocessor as well as Burst being enabled.
        [BurstDiscard]
        public static void Managed() => throw new InvalidOperationException("Burst ran the managed body. Enable Burst compilation.");

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Affine(float* xs, int n, float factor)
        {
            Managed();
            for (int i = 0; i < n; i++) xs[i] = xs[i] * factor + 1f;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Affine4(float* xs, int n, float factor)
        {
            Managed();
            var v = (float4*)xs;
            for (int i = 0; i < n / 4; i++) v[i] = v[i] * factor + 1f;
            for (int i = n & ~3; i < n; i++) xs[i] = xs[i] * factor + 1f;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Integrate(float* xs, float* speed, int n, float dt)
        {
            Managed();
            for (int i = 0; i < n; i++) xs[i] = xs[i] + speed[i] * dt;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void IntegrateChecked(float* xs, float* speed, int n, int count, float dt)
        {
            Managed();
            for (int i = 0; i < n; i++) xs[i] = xs[i] + (i < count ? speed[i] : 0f) * dt;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Guarded(float* xs, float* speed, int n, int count, float dt)
        {
            Managed();
            if (n != count) return;
            for (int i = 0; i < n; i++) xs[i] = xs[i] + speed[i] * dt;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Integrate4(float* xs, float* speed, int n, float dt)
        {
            Managed();
            var v = (float4*)xs;
            var s = (float4*)speed;
            for (int i = 0; i < n / 4; i++) v[i] = v[i] + s[i] * dt;
            for (int i = n & ~3; i < n; i++) xs[i] = xs[i] + speed[i] * dt;
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Iterate(float* xs, int n, float rate)
        {
            Managed();
            for (int i = 0; i < n; i++)
            {
                float x = xs[i];
                for (int step = 0; step < 8; step++) x = (rate * x) * (1f - x);
                xs[i] = x;
            }
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static void Iterate4(float* xs, int n, float rate)
        {
            Managed();
            var v = (float4*)xs;
            for (int i = 0; i < n / 4; i++)
            {
                float4 x = v[i];
                for (int step = 0; step < 8; step++) x = (rate * x) * (1f - x);
                v[i] = x;
            }
            for (int i = n & ~3; i < n; i++)
            {
                float x = xs[i];
                for (int step = 0; step < 8; step++) x = (rate * x) * (1f - x);
                xs[i] = x;
            }
        }

        [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
        public static float Energy(float* xs, int n)
        {
            Managed();
            float sum = 0f;
            for (int i = 0; i < n; i++) sum += xs[i] * xs[i];
            return sum;
        }
    }

    [BurstCompile(FloatMode = FloatMode.Strict, CompileSynchronously = true)]
    struct BuildJob : IJob
    {
        public NativeArray<float> values;
        public void Execute()
        {
            Compiled.Managed();
            for (int i = 0; i < values.Length; i++) values[i] = values[i] * 3f + 1f;
        }
    }

    public class NativeBurstTests
    {
        [OneTimeSetUp]
        public void SelectBuild()
        {
            // Entering Play builds the editor game again. Give the production loader the player's
            // compiled game only now, before the first call. Both runs use the same editor host.
            var release = Environment.GetEnvironmentVariable("PURR_BENCH_RELEASE");
            if (string.IsNullOrEmpty(release)) return;
            string folder = PurrLibrary.BuildFolder;
            string suffix = Path.GetExtension(release);
            int next = 1;
            foreach (var file in Directory.EnumerateFiles(folder, "game-*" + suffix))
                if (int.TryParse(Path.GetFileNameWithoutExtension(file).Substring(5), out var n)) next = System.Math.Max(next, n + 1);
            File.Copy(release, Path.Combine(folder, "game-" + next + suffix));
            PurrNative.Built();
        }

        const int Rounds = 15;
        static readonly double TickNs = 1e9 / Stopwatch.Frequency;
        static float sink;

        static void Report(string kernel, int n, string path, double[] ns)
        {
            Array.Sort(ns);
            Debug.Log(string.Format(CultureInfo.InvariantCulture,
                "[measured] {0} {1} {2} median_ns={3:F2} q1={4:F2} q3={5:F2}",
                kernel, n, path, ns[Rounds / 2], ns[Rounds / 4], ns[3 * Rounds / 4]));
        }

        static float[] Inputs(int n)
        {
            var xs = new float[n];
            for (int i = 0; i < n; i++) xs[i] = (1 + (i * 73 & 1023)) / 2048f;
            return xs;
        }

        static void Equal(float[] expected, float[] actual, string kernel)
        {
            Assert.AreEqual(expected.Length, actual.Length);
            for (int i = 0; i < expected.Length; i++)
                if (math.asuint(expected[i]) != math.asuint(actual[i]))
                    Assert.Fail($"{kernel} differs at {i}: {expected[i]:R} and {actual[i]:R}");
        }

        static double Time(Func<float> call, int reps)
        {
            float last = 0;
            long start = Stopwatch.GetTimestamp();
            for (int i = 0; i < reps; ++i) last = call();
            long end = Stopwatch.GetTimestamp();
            sink = last;
            return (end - start) * TickNs;
        }

        static void Measure(string kernel, NativeArray<float> data, float[] seed, params Func<float>[] calls)
        {
            int n = seed.Length;
            string[] names = { "Cheetah", "Burst", "Burst4", "BurstChecked" };
            var repetitions = new int[calls.Length];
            var samples = new double[calls.Length][];
            float[] expected = null;
            float returned = 0;
            for (int j = 0; j < calls.Length; j++)
            {
                data.CopyFrom(seed);
                float result = calls[j]();
                if (j == 0) { expected = data.ToArray(); returned = result; }
                else
                {
                    Equal(expected, data.ToArray(), kernel);
                    Assert.AreEqual(math.asuint(returned), math.asuint(result), kernel);
                }
                samples[j] = new double[Rounds];
                if (n == 19) continue; // Exercise the non-vector tail even for measurements with aligned counts.
                int count = 1;
                while (count < 131072 && Time(calls[j], count) < 1500000) count *= 2;
                repetitions[j] = count;
            }
            if (n == 19) return;
            for (int round = 0; round < Rounds; round++)
            {
                for (int k = 0; k < calls.Length; k++)
                {
                    int j = (round + k) % calls.Length;
                    data.CopyFrom(seed);
                    samples[j][round] = Time(calls[j], repetitions[j]) / repetitions[j];
                }
            }
            for (int j = 0; j < calls.Length; j++) Report(kernel, n, names[j], samples[j]);
        }

        static unsafe float* Ptr(NativeArray<float> xs) => (float*)NativeArrayUnsafeUtility.GetUnsafePtr(xs);

        [Test]
        public unsafe void Direct()
        {
            Assert.IsTrue(BurstCompiler.IsEnabled);
            Debug.Log($"[measured] Unity {Application.unityVersion}, {SystemInfo.processorType}, Burst strict, {Rounds} samples");
            foreach (int n in new[] { 19, 16, 4096, 65536, 1048576 })
            {
                var seed = Inputs(n);
                using var xs = new NativeArray<float>(seed, Allocator.Persistent);
                var velocity = Inputs(n);
                Array.Reverse(velocity);
                using var speed = new NativeArray<float>(velocity, Allocator.Persistent);
                const float factor = 1.00001f, dt = 0.015625f, rate = 3.9375f;
                Func<float> affine = () => { Compiled.Affine(Ptr(xs), n, factor); return 0; };
                Measure("Affine", xs, seed, () => { Kernels.Affine(xs, factor); return 0; }, affine,
                    () => { Compiled.Affine4(Ptr(xs), n, factor); return 0; });
                Measure("Helper", xs, seed, () => { NativeTerrain.Scale(xs, factor); return 0; }, affine);
                Measure("Integrate", xs, seed, () => { Kernels.Integrate(xs, speed, dt); return 0; },
                    () => { Compiled.Integrate(Ptr(xs), Ptr(speed), n, dt); return 0; },
                    () => { Compiled.Integrate4(Ptr(xs), Ptr(speed), n, dt); return 0; },
                    () => { Compiled.IntegrateChecked(Ptr(xs), Ptr(speed), n, speed.Length, dt); return 0; });
                Measure("Guarded", xs, seed, () => { Kernels.Guarded(xs, speed, dt); return 0; },
                    () => { Compiled.Guarded(Ptr(xs), Ptr(speed), n, speed.Length, dt); return 0; });
                Equal(velocity, speed.ToArray(), "velocity");
                if (n == 19)
                {
                    var prefix = new float[13];
                    Array.Copy(velocity, prefix, prefix.Length);
                    using var shorter = new NativeArray<float>(prefix, Allocator.Persistent);
                    Measure("Short", xs, seed, () => { Kernels.Integrate(xs, shorter, dt); return 0; },
                        () => { Compiled.IntegrateChecked(Ptr(xs), Ptr(shorter), n, shorter.Length, dt); return 0; });
                    Measure("ShortGuarded", xs, seed, () => { Kernels.Guarded(xs, shorter, dt); return 0; },
                        () => { Compiled.Guarded(Ptr(xs), Ptr(shorter), n, shorter.Length, dt); return 0; });
                    Equal(seed, xs.ToArray(), "short guard");
                }
                Measure("Iterate", xs, seed, () => { Kernels.Iterate(xs, rate); return 0; },
                    () => { Compiled.Iterate(Ptr(xs), n, rate); return 0; },
                    () => { Compiled.Iterate4(Ptr(xs), n, rate); return 0; });
                Measure("Energy", xs, seed, () => Kernels.Energy(xs), () => Compiled.Energy(Ptr(xs), n));
            }
            GC.KeepAlive(sink);
        }

        [UnityTest]
        public IEnumerator OwnedWorker()
        {
            Assert.IsTrue(BurstCompiler.IsEnabled);
            foreach (int n in new[] { 4096, 65536, 1048576 })
            {
                var seed = Inputs(n);
                var expected = Inputs(n);
                for (int i = 0; i < n; i++) expected[i] = expected[i] * 3f + 1f;
                var submit = new[] { new double[Rounds], new double[Rounds] };
                var elapsed = new[] { new double[Rounds], new double[Rounds] };
                for (int round = -2; round < Rounds; ++round)
                {
                    for (int k = 0; k < 2; k++)
                    {
                        int j = (round + k) & 1;
                        yield return null;
                        float[] result;
                        long start = Stopwatch.GetTimestamp(), queued;
                        if (j == 0)
                        {
                            var task = NativeTerrain.Build(seed);
                            queued = Stopwatch.GetTimestamp();
                            var wait = task.GetAwaiter();
                            while (!wait.IsCompleted) yield return null;
                            result = wait.GetResult();
                        }
                        else
                        {
                            using var owned = new NativeArray<float>(seed, Allocator.Persistent);
                            var handle = new BuildJob { values = owned }.Schedule();
                            JobHandle.ScheduleBatchedJobs();
                            queued = Stopwatch.GetTimestamp();
                            while (!handle.IsCompleted) yield return null;
                            handle.Complete();
                            result = owned.ToArray();
                        }
                        long end = Stopwatch.GetTimestamp();
                        if (round >= 0)
                        {
                            submit[j][round] = (queued - start) * TickNs;
                            elapsed[j][round] = (end - start) * TickNs;
                        }
                        Equal(expected, result, "worker");
                    }
                }
                Equal(Inputs(n), seed, "worker input");
                for (int j = 0; j < 2; j++)
                {
                    string path = j == 0 ? "Cheetah" : "Burst";
                    Report("Submit", n, path, submit[j]);
                    Report("Received", n, path, elapsed[j]);
                }
            }
        }
    }
}
#endif
