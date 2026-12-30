using PurrNet.Cheetah;
using UnityEngine;

// What of Unity's joints a simulated class's code is refused, each with what to write instead
// (Lowerer.Unity.Physics.Joints.Code.cs): a joint the Inspector may name, TryGetComponent, every joint of an object or
// of what's under it, the kind the code doesn't make yet, the members the simulation has nothing for, a joint set inside a
// larger expression (a PurrConfigurableJoint's drive's target too), a delayed Destroy and a joint made as an object, and
// a part of a joint's value the simulation never acts on, set to what would act in Unity
public class Joins : SimulatedIdentity
{
    public PurrHingeJoint shown; // expect: PCS0533
    public float speed;

    [Simulate]
    void Finds()
    {
        if (TryGetComponent<PurrHingeJoint>(out var hinge)) speed = 1; // expect: PCS0504
        foreach (var each in GetComponents<PurrHingeJoint>()) Destroy(each); // expect: PCS0504
        speed = GetComponentsInChildren<PurrHingeJoint>().Length; // expect: PCS0510
    }

    [Simulate]
    void Kinds()
    {
        gameObject.AddComponent<PurrConfigurableJoint>(); // expect: PCS0533
    }

    [Simulate]
    void Changes()
    {
        var hinge = GetComponent<PurrHingeJoint>();
        hinge.extendedLimits = true; // expect: PCS0533
        speed = hinge.massScale; // expect: PCS0533
        hinge.breakForce += 5; // expect: PCS0533
        Destroy(hinge, 2f); // expect: PCS0512
        var configurable = GetComponent<PurrConfigurableJoint>();
        configurable.xMotion = ConfigurableJointMotion.Free; // expect: PCS0533
        configurable.swapBodies = true; // expect: PCS0533
    }

    [Simulate]
    void Drives()
    {
        var configurable = GetComponent<PurrConfigurableJoint>();
        configurable.targetPosition += Vector3.up; // expect: PCS0533
        speed = (configurable.targetVelocity = Vector3.up).x; // expect: PCS0533
    }

    [Simulate]
    void Ignored()
    {
        var hinge = GetComponent<PurrHingeJoint>();
        var limits = hinge.limits;
        limits.bounciness = 0.5f; // expect: PCS0533
        limits.bounceMinVelocity = 0;
        var motor = new JointMotor { targetVelocity = 90, force = 10, freeSpin = true }; // expect: PCS0533
        hinge.limits = new JointLimits { min = -30, max = 30, bounciness = 0 };
        hinge.motor = motor;
    }

    [Simulate]
    void News()
    {
        var weld = new PurrFixedJoint(); // expect: PCS0533
    }

    // Plain C# can't add one either, itself or through what it calls
    static void Tie(Joins one) => one.gameObject.AddComponent<PurrHingeJoint>();
    static void Ties(Joins one) => Tie(one);
    [Simulate] void Tied() => Ties(this);
    void Update() => Ties(this); // expect: PCS0506
}
