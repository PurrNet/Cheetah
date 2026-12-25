using PurrNet.Cheetah;
using UnityEngine;

// Unity's OnJointBreak marked, written in the simulation's own form: the force it was handed is its first line where
// it reads it (a block's, an expression's made a block, one it changes), and nothing where it reads none or takes none
public class Lamp : SimulatedIdentity
{
    public float held;
    public int falls;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        float breakForce = j.force.magnitude;
        held = breakForce;
        falls += 1;
    }
}

public class Bulb : SimulatedIdentity
{
    public float held;

    [On<Events.JointBroke>] void OnJointBroke(Events.JointBroke j)
    {
        float force = j.force.magnitude;
        held = force;
    }
}

public class Sign : SimulatedIdentity
{
    public bool fallen;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j) => fallen = true;
}

public class Beam : SimulatedIdentity
{
    public float strain;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        float breakForce = j.force.magnitude;
        breakForce *= 0.5f;
        strain = breakForce;
    }
}

// Unmarked: told the form, which the fix writes with its mark in one step
public class Hook : SimulatedIdentity
{
    public int snaps;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        snaps += 1;
    }
}
