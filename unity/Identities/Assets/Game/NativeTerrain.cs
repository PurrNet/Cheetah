using PurrNet.Cheetah;
using Unity.Collections;

namespace Identities
{
    public struct NativePoint { public float x, y; }

    public static class NativeTerrain
    {
        static float Height(float x, float scale) => x * scale + 1f;

        [Worker] public static PurrTask<float[]> Build(float[] heights)
        {
            for (int i = 0; i < heights.Length; i++)
                heights[i] = Height(heights[i], 3f);
            return heights;
        }

        [Worker] public static PurrTask<float[]> Echo(float[] values)
        {
            return values;
        }

        [Worker] public static PurrTask<NativePoint[]> EchoPoints(NativePoint[] points)
        {
            return points;
        }

        [Worker] public static PurrTask<string[]> EchoLabels(string[] labels)
        {
            return labels;
        }

        [Native] public static NativePoint Offset(NativePoint p, float by) => new NativePoint { x = p.x + by, y = p.y };
        [Native] public static float Sample(float x) => Height(x, 2f);

        [Native] public static void Scale(NativeArray<float> heights, float scale)
        {
            for (int i = 0; i < heights.Length; i++)
                heights[i] = Height(heights[i], scale);
        }

        [Native] public static int Fill(int[] values)
        {
            for (int i = 0; i < values.Length; i++)
                values[i] = i + 1;
            return values.Length;
        }
    }
}
