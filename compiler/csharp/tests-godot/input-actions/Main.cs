using Godot;
using PurrNet.Cheetah;

// Godot's `Input` asked about the Input Map's actions in an input's `Sample`, in a tick and in the functions both call:
// what a tick asks is sent as the player's input, what only `Sample` asks stays on the player's machine
[assembly: Settings(title = "InputActions", tickRate = 60)]

public struct Main : IScene { }

public struct Controls : IInput
{
    public Vector2 Move;
    public bool Dash, Aim;
    public int Slot;

    public void Sample()
    {
        Move = Pressed.Steer();
        var dash = Input.IsActionJustPressed("fire");
        Dash = dash && !Input.IsActionJustReleased("zap wide");
        Aim = Pressed.Any("x") || Input.IsMouseButtonPressed(MouseButton.Right);
        if (Input.IsActionPressed("fire", true)) Slot = 2;
        if (new Trigger { Way = 0.5f }.Held()) Slot = 3;
    }
}

// Asked by `Sample` and by a tick: written once for each
public struct Trigger
{
    public float Way;
    public bool Held() => Input.GetActionStrength("fire") > Way;
}

public static class Pressed
{
    public static Vector2 Steer() => Input.GetVector("left", "right", "ui_up", "ui_down", 0.3f);
    public static bool Any(this string of) => Input.IsActionJustPressed("fire") || Deeper();
    static bool Deeper() => Input.IsActionPressed("zap wide");
}
