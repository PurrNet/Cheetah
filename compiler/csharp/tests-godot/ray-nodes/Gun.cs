using Godot;
using PurrNet.Cheetah;

// ...on a plain node, by a method that turns it first, and by a static one
public partial class Gun : SimulatedIdentity
{
    [Export] public RayCast3D Sight;
    public bool Aimed, Wide;

    [Simulate]
    void Step()
    {
        Quaternion = new Quaternion(Vector3.Up, 1f);
        Aim();
    }

    void Aim()
    {
        Sight.ForceRaycastUpdate();
        Aimed = Sight.IsColliding();
    }

    [Simulate]
    static void Widen(Gun gun)
    {
        gun.Position += Vector3.Up;
        gun.Sight.HitFromInside = true;
        gun.Sight.ForceRaycastUpdate();
        gun.Wide = gun.Sight.IsColliding();
    }
}
