using Godot;
using PurrNet.Cheetah;

// What its moves met, read as Godot's KinematicCollision3D: one that walks into what
// compiler/tests/e2e/godot_character3d.purr puts ahead of it, or goes between two walls by MoveAndCollide
public partial class Slides3D : SimulatedCharacterBody3D
{
    public bool Bounces;
    public Vector3 Speed;
    public int Met;
    public int Riders;
    public float Steep;
    public float Real;
    public float Last;
    public int Turns;
    public Vector3 Whole;

    [Simulate]
    void Step()
    {
        if (Bounces)
        {
            var hit = MoveAndCollide(Speed * Match.DeltaTime);
            if (hit == null) return;
            Turns += 1;
            Whole = hit.GetTravel() + hit.GetRemainder();
            Speed = Speed.Bounce(hit.GetNormal());
            return;
        }
        Velocity = Speed;
        MoveAndSlide();
        for (int i = 0; i < GetSlideCollisionCount(); i++)
        {
            var c = GetSlideCollision(i);
            if (c.GetCollider() is Rider3D)
            {
                Riders += c.GetCollisionCount();
                Steep = c.GetAngle(0, Vector3.Up);
            }
        }
        Met = GetSlideCollisionCount();
        KinematicCollision3D last = GetLastSlideCollision(); // The ground, as in Godot: what is ahead of it comes first
        if (last != null && last.GetNormal().Y > 0.9f)
        {
            Real = GetRealVelocity().X;
            Last = GetLastMotion().X;
        }
        if (last is null) Met = -1;
    }
}
