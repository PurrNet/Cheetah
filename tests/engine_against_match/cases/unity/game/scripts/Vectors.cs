using PurrNet.Cheetah;
using UnityEngine;

// What Vector3 and Vector2 give for a vector that goes round
public class Vectors : SimulatedIdentity
{
    public int ticks;
    public Vector3 angles, cross, project, plane, reflect, clamped, slerp, scaled, least, nothing, two, unclamped;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        float t = ticks * 0.2f;
        Vector3 a = new Vector3(Mathf.Cos(t), 0.5f, Mathf.Sin(t)) * 2, b = new Vector3(1, 1, 0);
        angles = new Vector3(Vector3.Angle(a, b), Vector3.SignedAngle(a, b, Vector3.up), Vector3.Dot(a, b));
        cross = Vector3.Cross(a, b);
        project = Vector3.Project(a, b);
        plane = Vector3.ProjectOnPlane(a, b);
        reflect = Vector3.Reflect(a, b.normalized);
        clamped = Vector3.ClampMagnitude(a, 1.5f);
        slerp = Vector3.Slerp(a, b, 0.3f);
        scaled = Vector3.Scale(a, b);
        least = Vector3.Min(a, b) + Vector3.Max(a, b) * 10;
        nothing = (a - a).normalized;
        Vector2 p = a, q = Vector2.right;
        two = new Vector3(Vector2.SignedAngle(p, q), Vector2.Perpendicular(p).x, Vector2.Angle(p, q));
        unclamped = Vector3.LerpUnclamped(a, b, 1.5f);
    }
}
