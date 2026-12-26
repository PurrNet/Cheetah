using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "TestMoves2DTest", tickRate = 60)]

public struct Main : IScene { }

// What a RigidBody2D would meet if it moved, as ../test-moves. (godot/tests/lower/test_moves2d.gd is the same)
public partial class TestMoves2D : SimulatedRigidBody2D
{
    public bool Grounded, Along, None, Lifted, Elsewhere;
    public float Ahead;
    public Vector2 Wall;

    // One with no shape of its own, which meets nothing
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new TestMoves2D());

    [Simulate]
    void Step()
    {
        Grounded = TestMove(GlobalTransform, Vector2.Down * 10f);
        Along = TestMove(GlobalTransform, Vector2.Right * 100f);
        Lifted = TestMove(GlobalTransform.Translated(Vector2.Up * 100f), Vector2.Down * 50f);
        Elsewhere = TestMove(new Transform2D(0f, new Vector2(0f, -200f)), new Vector2(1000f, 0f));
        var hit = MoveAndCollide(Vector2.Right * 1000f, true);
        if (hit != null)
        {
            Ahead = hit.GetTravel().X;
            Wall = hit.GetNormal();
        }
        None = MoveAndCollide(Vector2.Left * 1000f, true) == null;
    }
}
