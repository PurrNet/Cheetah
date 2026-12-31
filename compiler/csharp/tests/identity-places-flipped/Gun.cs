using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using UnityEngine;
using Transform = PurrNet.Cheetah.Builtins.Transform;
using static PurrNet.Cheetah.Match;

// A gun at 20 degrees that shoots where it points: along its right, and along its own x as TransformDirection has it. What
// it makes is asked where it is in the same tick
public class Gun : SimulatedIdentity
{
    public Vector3 angles, along, direction, madeAngles, madeDirection;
    public int ticks;

    [Simulate]
    void Aim()
    {
        angles = transform.eulerAngles;
        along = transform.right;
        direction = transform.TransformDirection(Vector3.right);
    }

    [Simulate]
    void Shoot()
    {
        ticks += 1;
        if (ticks != 3) return;
        var shot = Spawn(new Shot(), new Transform { localRotation = Quaternion.Euler(0, 0, 10), localScale = Vector3.one }).GetComponent<Shot>();
        shot.transform.SetParent(transform, false);
        madeAngles = shot.transform.eulerAngles;
        madeDirection = shot.transform.TransformDirection(Vector3.right);
    }
}
