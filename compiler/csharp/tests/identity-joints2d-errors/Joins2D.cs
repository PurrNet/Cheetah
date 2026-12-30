using PurrNet.Cheetah;
using UnityEngine;

// What of the package's 2D joints a simulated class's code is refused, each with what to write instead
// (Lowerer.Unity.Physics2D.Joints.cs): a joint the Inspector may name, TryGetComponent, GetComponents, AddComponent,
// where the joint holds its bodies, what Box2D's joints don't keep, a member set inside a larger expression, a
// read-only one set, a delayed Destroy and a joint made as an object
public class Joins2D : SimulatedIdentity
{
    public PurrHingeJoint2D shown; // expect: PCS0533
    public float speed;

    [Simulate]
    void Finds()
    {
        if (TryGetComponent<PurrHingeJoint2D>(out var hinge)) speed = 1; // expect: PCS0504
        speed = GetComponents<PurrHingeJoint2D>().Length; // expect: PCS0504
    }

    [Simulate]
    void Makes()
    {
        gameObject.AddComponent<PurrHingeJoint2D>(); // expect: PCS0533
    }

    [Simulate]
    void Changes()
    {
        var hinge = GetComponent<PurrHingeJoint2D>();
        hinge.anchor = Vector2.up; // expect: PCS0533
        speed = hinge.limitState == JointLimitState2D.UpperLimit ? 1 : 0; // expect: PCS0533
        speed = hinge.GetMotorTorque(0.02f); // expect: PCS0533
        speed = hinge.GetReactionForce(0.02f).x; // expect: PCS0533
        hinge.breakAction = JointBreakAction2D.Disable; // expect: PCS0533
        hinge.breakForce += 5; // expect: PCS0533
        Destroy(hinge, 2f); // expect: PCS0512
        var slider = GetComponent<PurrSliderJoint2D>();
        slider.angle = 30; // expect: PCS0533
        var rope = GetComponent<PurrDistanceJoint2D>();
        rope.autoConfigureDistance = true; // expect: PCS0533
        hinge.connectedAnchor = Vector2.up; // expect: PCS0533
        hinge.autoConfigureConnectedAnchor = false; // expect: PCS0533
        hinge.useConnectedAnchor = false; // expect: PCS0533
        slider.autoConfigureAngle = false; // expect: PCS0533
        GetComponent<PurrSpringJoint2D>().autoConfigureDistance = false; // expect: PCS0533
        speed = hinge.GetReactionTorque(0.02f); // expect: PCS0533
        speed = slider.limitState == JointLimitState2D.Inactive ? 1 : 0; // expect: PCS0533
        speed = slider.GetMotorForce(0.02f); // expect: PCS0533
        speed = GetComponent<PurrWheelJoint2D>().GetMotorTorque(0.02f); // expect: PCS0533
        var motor = new JointMotor2D { motorSpeed = 1 };
        motor = new JointMotor2D(); // (made with nothing named: Unity's zeros)
        hinge.motor = motor;
    }

    [Simulate]
    void News()
    {
        var weld = new PurrFixedJoint2D(); // expect: PCS0533
    }
}
