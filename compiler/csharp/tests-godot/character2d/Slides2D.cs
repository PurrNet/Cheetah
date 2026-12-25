using Godot;
using PurrNet.Cheetah;

// MoveAndCollide alone in 2D, so nothing is kept of MoveAndSlide's
public partial class Slides2D : SimulatedCharacterBody2D
{
    public Vector2 Speed;
    public int Turns;

    [Simulate]
    void Step()
    {
        var hit = MoveAndCollide(Speed * Match.DeltaTime);
        if (hit is not null)
        {
            Turns += 1;
            Speed = Speed.Bounce(hit.GetNormal());
            if (hit.GetAngle() < 0.5f) Turns += 100;
        }
    }
}
