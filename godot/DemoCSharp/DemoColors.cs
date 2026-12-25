using Godot;

public static class DemoColors
{
    static readonly Color[] Palette =
    {
        new Color(0.25f, 0.65f, 1.0f),
        new Color(1.0f, 0.4f, 0.3f),
        new Color(0.3f, 0.85f, 0.45f),
        new Color(0.95f, 0.8f, 0.25f),
    };

    static readonly string[] Names = { "Blue", "Red", "Green", "Gold" };

    public static Color Of(int number) => Palette[Mathf.Abs(number) % Palette.Length];
    public static string NameOf(int number) => Names[Mathf.Abs(number) % Names.Length];
}
