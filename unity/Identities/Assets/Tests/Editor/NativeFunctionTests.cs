using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine.TestTools;
using Unity.Collections;

namespace Identities.EditorTests
{
    public class NativeFunctionTests
    {
        [UnityTest]
        public System.Collections.IEnumerator WorkerWithoutRunner()
        {
            var values = new[] { 1f, 4f };
            var task = NativeTerrain.Build(values).With(WorkerPriority.Urgent);
            Assert.IsFalse(task.GetAwaiter().IsCompleted);
            values[0] = 50;
            var cancelled = NativeTerrain.Build(values);
            cancelled.Cancel();
            while (!task.GetAwaiter().IsCompleted) yield return null;
            CollectionAssert.AreEqual(new[] { 4f, 13f }, task.GetAwaiter().GetResult());
            CollectionAssert.AreEqual(new[] { 50f, 4f }, values);
        }

        static uint FloatBits(float value) => System.BitConverter.ToUInt32(System.BitConverter.GetBytes(value), 0);
        static float FloatFromBits(uint bits) => System.BitConverter.ToSingle(System.BitConverter.GetBytes(bits), 0);

        [Test]
        public void WorkerArrayLayoutAndCapacity()
        {
            var schema = new PurrSchema
            {
                shapes = new[]
                {
                    new PurrSchemaShape { type = "float", kind = "float", dim = 1, size = 4 },
                    new PurrSchemaShape { type = "List<float>", kind = "list", size = 8, item = 0 },
                    new PurrSchemaShape { type = "string", kind = "text", size = 8 },
                    new PurrSchemaShape { type = "List<string>", kind = "list", size = 8, item = 2 },
                    new PurrSchemaShape { type = "double", kind = "double", dim = 1, size = 8 },
                    new PurrSchemaShape { type = "List<double>", kind = "list", size = 8, item = 4 },
                },
            };
            Assert.IsInstanceOf<PurrDirectArrayCodec<float>>(PurrCodecs.Make(typeof(float[]), schema, 1));
            Assert.IsInstanceOf<PurrArrayCodec<string>>(PurrCodecs.Make(typeof(string[]), schema, 3));
            Assert.IsNull(PurrCodecs.Make(typeof(float[]), schema, 5));

            var writer = new PurrLocalWriter(null);
            writer.Reserve(16, out _);
            Assert.Throws<System.ArgumentOutOfRangeException>(() => writer.ReserveRaw(int.MaxValue, out _));
            writer.ReserveRaw(4, out var offset);
            Assert.AreEqual(16, offset);
        }

        [UnityTest]
        public System.Collections.IEnumerator WorkerBulkArrayTransferAndFallback()
        {
            // Empty float[]
            var emptyTask = NativeTerrain.Echo(System.Array.Empty<float>()).With(WorkerPriority.Urgent);
            while (!emptyTask.GetAwaiter().IsCompleted) yield return null;
            Assert.AreEqual(0, emptyTask.GetAwaiter().GetResult().Length);

            // Special IEEE-754 bit patterns including -0.0f, subnormals, infinities and custom NaN payloads
            uint[] specialBits =
            {
                0x00000000u, 0x80000000u, 0x00000001u, 0x80000001u,
                0x7f800000u, 0xff800000u, 0x7fc01234u, 0xffc0abcdu,
                0x3f800000u, 0xbf800000u, 0x3f800001u, 0x40490fdbu,
                0x007fffffu, 0x7f7fffffu, 0xff7fffffu, 0x3eaaaaabu,
                0x42c80000u, 0xc2c80000u, 0x7fc12345u,
            };
            var special = new float[specialBits.Length];
            for (int i = 0; i < specialBits.Length; i++) special[i] = FloatFromBits(specialBits[i]);
            var specialTask = NativeTerrain.Echo(special).With(WorkerPriority.Urgent);
            special[0] = 999f; // Caller mutation after submission must not affect worker's owned copy
            while (!specialTask.GetAwaiter().IsCompleted) yield return null;
            var gotSpecial = specialTask.GetAwaiter().GetResult();
            Assert.AreEqual(specialBits.Length, gotSpecial.Length);
            for (int i = 0; i < specialBits.Length; i++)
                Assert.AreEqual(specialBits[i], FloatBits(gotSpecial[i]), $"bit mismatch at {i}");

            // Larger float[] bulk transfer + ownership isolation
            var bulk = new float[4096];
            for (int i = 0; i < bulk.Length; i++) bulk[i] = (i - 2048) * 0.25f;
            var bulkTask = NativeTerrain.Build(bulk).With(WorkerPriority.Urgent);
            bulk[10] = -12345f;
            while (!bulkTask.GetAwaiter().IsCompleted) yield return null;
            var gotBulk = bulkTask.GetAwaiter().GetResult();
            Assert.AreEqual(bulk.Length, gotBulk.Length);
            Assert.AreEqual(((10 - 2048) * 0.25f) * 3f + 1f, gotBulk[10]);
            Assert.AreEqual(((4095 - 2048) * 0.25f) * 3f + 1f, gotBulk[4095]);

            // Matching unmanaged struct array (direct bulk path)
            var points = new[] { new NativePoint { x = 1.5f, y = -2.25f }, new NativePoint { x = 3f, y = 4f } };
            var pointsTask = NativeTerrain.EchoPoints(points).With(WorkerPriority.Urgent);
            points[0] = new NativePoint { x = 99f, y = 99f };
            while (!pointsTask.GetAwaiter().IsCompleted) yield return null;
            var gotPoints = pointsTask.GetAwaiter().GetResult();
            Assert.AreEqual(2, gotPoints.Length);
            Assert.AreEqual(1.5f, gotPoints[0].x);
            Assert.AreEqual(-2.25f, gotPoints[0].y);
            Assert.AreEqual(3f, gotPoints[1].x);
            Assert.AreEqual(4f, gotPoints[1].y);

            // Non-direct element array (fallback codec path)
            var labels = new[] { "alpha", "", "gamma" };
            var labelsTask = NativeTerrain.EchoLabels(labels).With(WorkerPriority.Urgent);
            labels[0] = "changed";
            while (!labelsTask.GetAwaiter().IsCompleted) yield return null;
            CollectionAssert.AreEqual(new[] { "alpha", "", "gamma" }, labelsTask.GetAwaiter().GetResult());

            // One list entry plus its strings, at and across the inline header boundary.
            foreach (int count in new[] { 15, 16, 48, 1 })
            {
                var many = new string[count];
                for (int i = 0; i < count; i++) many[i] = new string((char)('a' + i % 26), 37 + i);
                var echo = NativeTerrain.EchoLabels(many).With(WorkerPriority.Urgent);
                while (!echo.GetAwaiter().IsCompleted) yield return null;
                CollectionAssert.AreEqual(many, echo.GetAwaiter().GetResult());
            }
        }

        [Test]
        public void NativeCallsWithoutRunner()
        {
            Assert.AreEqual(7f, NativeTerrain.Sample(3f));
            var moved = NativeTerrain.Offset(new NativePoint { x = 1, y = 2 }, 9);
            Assert.AreEqual(10, moved.x);
            Assert.AreEqual(2, moved.y);
            int[] a = new int[1031];
            Assert.AreEqual(a.Length, NativeTerrain.Fill(a));
            Assert.AreEqual(1031, a[1030]);
            Assert.AreEqual(0, NativeTerrain.Fill(System.Array.Empty<int>()));
            Assert.Throws<System.ArgumentNullException>(() => NativeTerrain.Fill(null));
            using var heights = new NativeArray<float>(new float[] { 1, 2, 3, 4, 5 }, Allocator.Temp);
            NativeTerrain.Scale(heights, 3);
            CollectionAssert.AreEqual(new float[] { 4, 7, 10, 13, 16 }, heights.ToArray());
        }
    }
}
