using Godot;
using PurrNet.Cheetah;

public partial class C08Bob : SimulatedRigidBody3D
{
    public float MinY = 100.0f;
    public float MaxDistError;

    [Simulate]
    void Step()
    {
        if (Position.Y < MinY) MinY = Position.Y;
        float dist = Position.DistanceTo(new Vector3(8.0f, 6.0f, 0.0f));
        float err = Mathf.Abs(dist - 2.0f);
        if (err > MaxDistError) MaxDistError = err;
    }
}
