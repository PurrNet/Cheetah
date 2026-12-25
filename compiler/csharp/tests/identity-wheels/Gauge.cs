// What a machine shows of a wheel: its mesh placed by hand in a plain [View], which is handed the object's own wheel as
// [Simulate] is, another wheel read through a field, and both in a [View, Native], lowered as the simulation is.

using PurrNet.Cheetah;
using UnityEngine;

public class Gauge : SimulatedIdentity
{
    public PurrWheelCollider watched;
    public Transform mesh;
    [Local] public float turns, slip, other;
    [Local] public Vector3 at;
    [Local] public Quaternion turned;

    [View]
    void Shows(PurrWheelCollider wheel)
    {
        wheel.GetWorldPose(out var position, out var rotation);
        mesh.SetPositionAndRotation(position, rotation);
        if (wheel.GetGroundHit(out WheelHit hit))
            slip = hit.sidewaysSlip;
    }

    [View]
    void Watches() => other = watched != null ? watched.rpm : 0;

    [View, Native]
    void Quick(PurrWheelCollider wheel)
    {
        turns += wheel.rpm / 60 * Time.deltaTime;
        wheel.GetWorldPose(out at, out turned);
        if (watched != null && watched.GetGroundHit(out var hit))
            slip = hit.forwardSlip;
    }
}
