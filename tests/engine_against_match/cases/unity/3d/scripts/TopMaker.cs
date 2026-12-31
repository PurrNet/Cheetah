using PurrNet.Cheetah;
using UnityEngine;

// Makes two of a prefab, and gives the first a limit of its own before the second is made. How fast they and one of the
// scene's own may spin, and do
public class TopMaker : SimulatedIdentity
{
    public Spinner prefab;
    public PurrRigidbody placed;
    public float placedMay, firstMay, secondMay;
    public Vector3 placedSpin, firstSpin, secondSpin;
    public int ticks;
    PurrRigidbody first, second;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 5) first = Instantiate(prefab, new Vector3(5, 0, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        if (ticks == 15) first.maxAngularVelocity = 12;
        if (ticks == 20) second = Instantiate(prefab, new Vector3(-5, 0, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        placedMay = placed.maxAngularVelocity;
        placedSpin = placed.angularVelocity;
        if (ticks > 10)
        {
            firstMay = first.maxAngularVelocity;
            firstSpin = first.angularVelocity;
        }
        if (ticks > 25)
        {
            secondMay = second.maxAngularVelocity;
            secondSpin = second.angularVelocity;
        }
    }
}
