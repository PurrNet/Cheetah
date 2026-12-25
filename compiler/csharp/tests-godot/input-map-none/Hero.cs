using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// With no project.godot over the code there is no Input Map to read: Godot's own actions have Godot's own keys, the
// usual names their usual ones, and any other is never held
[assembly: Settings(title = "InputMapNone", tickRate = 60)]

public struct Main : IScene { }

public struct Controls : IInput
{
    public Vector2 Move;
    public bool Jump, Dash;

    public void Sample()
    {
        Move = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        Jump = Input.IsActionPressed("jump");
        Dash = Input.IsActionPressed("dash_of_my_own");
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
        if (input.Jump || input.Dash)
            At.Y = 0f;
    }
}
