using PurrNet.Cheetah;
using UnityEngine;

// Hung by a joint that breaks: Unity hands OnJointBreak the force the joint held, which the lamp keeps. Its form takes
// the physics' JointBroke, and the force is its first line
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
