using Godot;
using PurrNet.Cheetah;

// What a RigidBody3D would meet if it moved: TestMove, and MoveAndCollide as a test, which move
// nothing (godot/tests/lower/test_moves3d.gd is the same, which compiler/tests/e2e/godot_test_moves.purr runs)
public partial class TestMoves3D : SimulatedRigidBody3D
{
    public bool Grounded, Along, None, Lifted, Elsewhere;
    public float Ahead;
    public Vector3 Wall;
    public int Kept;

    [Simulate]
    void Step()
    {
        Grounded = TestMove(GlobalTransform, Vector3.Down * 0.1f);
        Along = TestMove(motion: Vector3.Right, from: GlobalTransform);
        Lifted = TestMove(GlobalTransform.Translated(Vector3.Up), Vector3.Down * 0.5f);
        Elsewhere = TestMove(new Transform3D(Basis.Identity, new Vector3(0f, 2f, 0f)), new Vector3(10f, 0f, 0f));
        var hit = MoveAndCollide(Vector3.Right * 10f, true);
        if (hit != null)
        {
            Ahead = hit.GetTravel().X;
            Wall = hit.GetNormal();
        }
        var most = MoveAndCollide(Vector3.Right * 10f, testOnly: true, maxCollisions: 4);
        if (most != null) Kept = most.GetCollisionCount();
        None = MoveAndCollide(Vector3.Left * 10f, true) == null;
    }
}
