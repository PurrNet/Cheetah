using Unity.Collections;
using PurrNet.Cheetah;

public struct Main : IScene { }
public struct Point { public float x, y; }

public static class Terrain
{
    static float Height(float x, float scale) => x * scale + 1f;

    [Native] public static Point Offset(Point p, float by) => new Point { x = p.x + by, y = p.y };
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
