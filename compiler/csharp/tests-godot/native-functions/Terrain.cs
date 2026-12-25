using PurrNet.Cheetah;

public struct Main : IScene { }

public static class Terrain
{
    [Native] public static int Fill(int[] values)
    {
        for (int i = 0; i < values.Length; i++)
            values[i] = i + 1;
        return values.Length;
    }

    [Native] public static float Sample(float x) => x * 2f + 1f;
}
