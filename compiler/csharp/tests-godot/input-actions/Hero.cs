using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Hero : SimulatedIdentity
{
    const string Fire = "fire";
    public Vector2 At;
    public Vector3 Origin;
    public int N;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Hero(), new Owner { player = joined.Player });
    }

    [Simulate]
    void Go(Controls input)
    {
        At += input.Move;
        if (input.Dash || input.Aim || new Trigger().Held()) N += input.Slot;
        if ("x".Any()) N++;
        var turn = Input.GetAxis("left", "right");
        At.X += turn * Match.DeltaTime + turn;
        if (Input.IsActionJustPressed(Fire) && Input.IsActionPressed("fire")) N++;
        At = Mathf.Clamp(Input.GetActionRawStrength(action: "fire"), 0f, 1f) * Input.GetVector("left", "right", "ui_up", "ui_down");
        Origin = GetViewport().GetCamera3D().ProjectRayOrigin(GetViewport().GetMousePosition() + Input.GetVector("left", "right", "ui_up", "ui_down") * 4f);
        if (Input.IsKeyPressed(Key.K)) N++;
    }

    // (Godot's own Input, on each player's machine)
    [View]
    void Show() => Visible = Input.IsActionPressed("fire");
}
