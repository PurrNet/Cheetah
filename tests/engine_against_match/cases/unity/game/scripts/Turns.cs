using PurrNet.Cheetah;
using UnityEngine;

// What Quaternion gives for turns that go on
public class Turns : SimulatedIdentity
{
    public int ticks;
    public Vector3 turned, euler, axis, between, look, back, lerp, slerp, times, angles, flat;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        Quaternion a = Quaternion.Euler(ticks * 7, ticks * 13, ticks * 5), b = Quaternion.AngleAxis(ticks * 20, new Vector3(1, 1, 0));
        Vector3 v = new Vector3(1, 2, 3);
        turned = a * v;
        euler = Quaternion.Euler(20, ticks * 13, 30).eulerAngles;
        axis = b * v;
        between = Quaternion.FromToRotation(v, turned) * Vector3.right;
        look = Quaternion.LookRotation(turned, axis) * v;
        back = Quaternion.Inverse(a) * v;
        lerp = Quaternion.Lerp(a, b, 0.3f) * v;
        slerp = Quaternion.Slerp(a, b, 0.3f) * v;
        times = a * b * v;
        angles = new Vector3(Quaternion.Angle(a, b), Quaternion.Dot(a, b), 0);
        flat = Quaternion.LookRotation(new Vector3(turned.x, 0, turned.z)).eulerAngles;
    }
}
