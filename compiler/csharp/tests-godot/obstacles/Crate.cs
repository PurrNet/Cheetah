using Godot;
using PurrNet.Cheetah;

// An obstacle that code gives its own node and takes away, and the ground it is itself
public partial class Crate : SimulatedRigidBody3D
{
    [Export] public float Wide = 1f;
    [Export] public NavigationObstacle3D Around;

    [On<Events.Spawned>]
    void Stand() => Navigation.SetObstacle(this, Outline(Wide));

    static Navigation.Obstacle Outline(float size) => new Navigation.Obstacle
    {
        Vertices = new[] { new Vector3(-size, 0, -size), new Vector3(size, 0, -size), new Vector3(size, 0, size), new Vector3(-size, 0, size) },
        AvoidanceLayers = 1 << 2,
        AffectNavigationMesh = true,
    };

    [On<Events.Touched>]
    void Broken()
    {
        Navigation.RemoveObstacle(this);
        Around.Position += Vector3.Up; // expect: PCS0938
    }

    [Simulate]
    static void Lay(Crate crate)
    {
        if (crate.Wide > 3f) Navigation.SetGround(crate, Navigation.NavMesh.FromMesh(new Geometry.Mesh()), 0.25f);
    }
}
