using System.Linq;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// A search whose lambda asks Godot's vectors, quaternions and Mathf: they work a value out and change nothing
[assembly: Settings(title = "LinqNearest", tickRate = 60)]

public struct Main : IScene { }

public partial class Nearest : SimulatedIdentity
{
    public Vector3 Aim;
    public int Near;
    public bool Any, Ahead, Level;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Nearest());
        Spawn(new Enemy { Health = 3 });
    }

    [Simulate]
    void Step()
    {
        var nearest = FindAll<Enemy>().OrderBy(e => e.Position.DistanceTo(Position)).FirstOrDefault();
        if (nearest != null) Aim = Position.DirectionTo(nearest.Position);
        var weak = FindAll<Enemy>().Where(e => e.Health < 5).MinBy(e => e.Position.DistanceSquaredTo(Position));
        if (weak != null) Aim = (weak.Position - Position).Normalized();
        Near = FindAll<Enemy>().Count(e => (e.Position - Position).Length() < 10);
        Any = FindAll<Enemy>().Any(e => (e.Position - Position).LengthSquared() < 4);
        Ahead = FindAll<Enemy>().Any(e => (e.Position - Position).Normalized().Dot(Quaternion * Vector3.Forward) > 0.9f);
        Level = FindAll<Enemy>().All(e => Mathf.Abs(e.Position.Y - Position.Y) < 1);
    }
}
