using PurrNet.Cheetah;
using UnityEngine;

// An expression's body that reads the force: its form's body is a block of the force's line and the expression
public class Bulb : SimulatedIdentity
{
    public float held;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        float force = j.force.magnitude;
        held = force;
    }
}
