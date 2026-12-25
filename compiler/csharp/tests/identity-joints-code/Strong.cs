// A hinge whose motor pushes with all it has, as Unity's code writes it (`force = Mathf.Infinity`): the most torque the
// package's joints take, 1e12, and the joint stays. It spins the box at 90 degrees a second about its x, then at tick
// 20 by an infinity worked out as it runs at -45; at tick 30 a motor of NaN keeps the speed and force it had. Each tick
// reads the force back.

using PurrNet.Cheetah;
using UnityEngine;

public class Strong : SimulatedIdentity
{
    public float zero, force;
    public int ticks, there;
    PurrHingeJoint hinge;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.useMotor = true;
            hinge.motor = new JointMotor { targetVelocity = 90, force = Mathf.Infinity };
            return;
        }
        if (hinge == null)
            return;
        there += 1;
        force = hinge.motor.force;
        if (ticks == 20)
            hinge.motor = new JointMotor { targetVelocity = -45, force = 1 / zero };
        if (ticks == 30)
            hinge.motor = new JointMotor { targetVelocity = zero / zero, force = zero / zero };
    }
}
