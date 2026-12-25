using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "CharacterTemplate2D", tickRate = 60)]

public struct Main : IScene { }

// Godot 4.7's own script for a CharacterBody2D (Create Script > Basic Movement), with the base class and the callback
// changed
public partial class Template2D : SimulatedCharacterBody2D
{
    public const float Speed = 300.0f;
    public const float JumpVelocity = -400.0f;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Template2D(), new Owner { player = joined.Player });
    }

    [Simulate, With<Owner>]
    void Step()
    {
        Vector2 velocity = Velocity;

        // Add the gravity.
        if (!IsOnFloor())
        {
            velocity += GetGravity() * (float)Match.DeltaTime;
        }

        // Handle Jump.
        if (Input.IsActionJustPressed("ui_accept") && IsOnFloor())
        {
            velocity.Y = JumpVelocity;
        }

        // Get the input direction and handle the movement/deceleration.
        // As good practice, you should replace UI actions with custom gameplay actions.
        Vector2 direction = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        if (direction != Vector2.Zero)
        {
            velocity.X = direction.X * Speed;
        }
        else
        {
            velocity.X = Mathf.MoveToward(Velocity.X, 0, Speed);
        }

        Velocity = velocity;
        MoveAndSlide();
    }
}
