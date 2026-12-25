// A lamp hung from the ceiling by a joint that breaks: its handler of JointBroke runs once, as the joint goes, and
// keeps the force the joint held, its length what Unity hands OnJointBreak (`currentForce`'s).

using PurrNet.Cheetah;
using UnityEngine;

public class Lamp : SimulatedIdentity
{
    public int broken;
    public float force;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        float breakForce = j.force.magnitude;
        broken += 1;
        force = breakForce;
    }
}
