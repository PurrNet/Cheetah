using Godot;
using PurrNet.Cheetah;

public partial class C08Dumbbell : SimulatedRigidBody3D
{
    public bool UpperHit;
    public float UpperHitY;

    [Simulate]
    void Step()
    {
        var space = GetWorld3D().DirectSpaceState;
        var query = PhysicsRayQueryParameters3D.Create(new Vector3(-3.0f, 5.0f, 0.0f), new Vector3(-3.0f, -1.0f, 0.0f));
        var hit = space.IntersectRay(query);
        if (hit.Count > 0)
        {
            UpperHit = true;
            UpperHitY = hit["position"].AsVector3().Y;
        }
    }
}
