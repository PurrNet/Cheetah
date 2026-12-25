using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "CharacterTemplate3D", tickRate = 60)]

public struct Main : IScene { }

public struct Controls : IInput
{
    public Vector2 Move;
    public bool Jump;

    public void Sample()
    {
        Move = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        Jump = Input.IsActionJustPressed("ui_accept");
    }
}

// Godot 4.7's own script for a CharacterBody3D (Create Script > Basic Movement), with the base class, the callback and
// where it reads the keys changed
public partial class Template3D : SimulatedCharacterBody3D
{
    public const float Speed = 5.0f;
    public const float JumpVelocity = 4.5f;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Template3D(), new Owner { player = joined.Player });
        Spawn(new Mark());
        Spawn(new Turns());
    }

    [Simulate]
    void Step(Controls input)
    {
        Vector3 velocity = Velocity;

        // Add the gravity.
        if (!IsOnFloor())
        {
            velocity += GetGravity() * (float)Match.DeltaTime;
        }

        // Handle Jump.
        if (input.Jump && IsOnFloor())
        {
            velocity.Y = JumpVelocity;
        }

        // Get the input direction and handle the movement/deceleration.
        // As good practice, you should replace UI actions with custom gameplay actions.
        Vector2 inputDir = input.Move;
        Vector3 direction = (Transform.Basis * new Vector3(inputDir.X, 0, inputDir.Y)).Normalized();
        if (direction != Vector3.Zero)
        {
            velocity.X = direction.X * Speed;
            velocity.Z = direction.Z * Speed;
        }
        else
        {
            velocity.X = Mathf.MoveToward(Velocity.X, 0, Speed);
            velocity.Z = Mathf.MoveToward(Velocity.Z, 0, Speed);
        }

        Velocity = velocity;
        MoveAndSlide();
    }
}
