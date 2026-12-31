// Physics2D.maxRotationSpeed, which is every body's: how many degrees one turns in a step at most

using PurrNet.Cheetah;
using UnityEngine;

public class Manager2D : SimulatedIdentity
{
    public PurrRigidbody2D wheel;
    public int ticks;
    public float project, tenth, least;

    [Simulate]
    void Run()
    {
        ticks++;
        wheel.angularVelocity = 40000; // expect: PCS0938
        if (ticks == 1)
            project = Physics2D.maxRotationSpeed;
        if (ticks == 3)
        {
            Physics2D.maxRotationSpeed /= 36;
            tenth = Physics2D.maxRotationSpeed;
        }
        if (ticks == 5)
        {
            Physics2D.maxRotationSpeed = -5;
            least = Physics2D.maxRotationSpeed;
        }
    }
}
