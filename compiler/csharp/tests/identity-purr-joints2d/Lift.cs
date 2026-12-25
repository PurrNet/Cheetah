// A box on a slider along the world's up, its code driving it at 1 meter a second: the slider measures the world's
// end from the box's, so the box goes down at 1 and its translation grows by 0.02 a tick
using PurrNet.Cheetah;
using UnityEngine;

public class Lift : SimulatedIdentity
{
    public int ticks;
    public float translation, speed;

    [Simulate]
    void FixedUpdate()
    {
        var slider = GetComponent<PurrSliderJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            slider.motor = new JointMotor2D { motorSpeed = 1, maxMotorTorque = 1000 };
            slider.useMotor = true;
        }
        translation = slider.jointTranslation;
        speed = slider.jointSpeed;
    }
}
