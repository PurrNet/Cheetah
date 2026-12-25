using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Godot's `Input` in an input's `Sample`, bound as this folder's project.godot binds its actions, and `Sample` with no
// parameter, which is handed the devices its code reads
[assembly: Settings(title = "InputMap", tickRate = 60)]

public struct Main : IScene { }

public struct Controls : IInput
{
    public Vector2 Move;
    public float Turn, Pull;
    public bool Dash, Zap, Accept, Sprint, Aim, Map;
    public float Draw;

    public void Sample()
    {
        Move = Input.GetVector("move_left", "move_right", "move_up", "move_down");
        Turn = Input.GetAxis("move_left", "move_right");
        Pull = Input.GetActionStrength("pull");
        Dash = Input.IsActionJustPressed("dash");
        Zap = Input.IsActionPressed("zap wide");
        Accept = Input.IsActionJustReleased("ui_accept");
        Sprint = Input.IsKeyPressed(Key.Shift);
        Aim = Input.IsMouseButtonPressed(MouseButton.Right);
        Map = Input.IsPhysicalKeyPressed(Key.M);
        Draw = Input.GetActionRawStrength("pull");
    }
}

public partial class Hero : SimulatedIdentity
{
    public Vector2 At;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Hero(), new Owner { player = joined.Player });
    }

    [Simulate]
    void Go(Controls input)
    {
        At += input.Move * Match.DeltaTime;
        At.X += input.Turn + input.Pull + input.Draw;
        if (input.Dash || input.Zap || input.Accept || input.Sprint || input.Aim || input.Map)
            At.Y = 0f;
    }
}
