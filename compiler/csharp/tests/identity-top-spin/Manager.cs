// Rigidbody.maxAngularVelocity and Physics.defaultMaxAngularSpeed as the game plays. A body is made with the default of that
// moment and keeps it, as in Unity, or has its own once code sets it. Where the project's is 50, Unity 6000.0.85f2 gave the
// numbers the test expects.

using PurrNet.Cheetah;
using UnityEngine;

public class Manager : SimulatedIdentity
{
    public Top topPrefab;
    public PurrRigidbody placed; // In the scene from the start
    public PurrRigidbody first, second, third;
    public int ticks;
    public float project, placedMay, firstMay, firstAtOnce, secondMay, thirdMay, own, scaled, turnedOver, endless;

    // As Unity's Awake: the scene's own bodies have the project's already, whichever object comes first
    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        project = Physics.defaultMaxAngularSpeed;
        Physics.defaultMaxAngularSpeed = 20;
    }

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks == 1)
        {
            placedMay = placed.maxAngularVelocity; // expect: PCS0938
            first = Instantiate(topPrefab, new Vector3(0, 10, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
            firstAtOnce = first.maxAngularVelocity; // expect: PCS0938
        }
        if (ticks == 3)
            Physics.defaultMaxAngularSpeed += 10;
        if (ticks == 4)
            second = Instantiate(topPrefab, new Vector3(0, 20, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        if (ticks == 5)
        {
            Physics.defaultMaxAngularSpeed -= 4;
            Physics.defaultMaxAngularSpeed--;
        }
        if (ticks == 6)
        {
            firstMay = first.maxAngularVelocity;
            secondMay = second.maxAngularVelocity; // expect: PCS0938
            first.maxAngularVelocity = 3;
            own = first.maxAngularVelocity;
            // A copy of the prefab has the default, and nothing of what was set on another
            third = Instantiate(topPrefab, new Vector3(0, 30, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        }
        if (ticks == 8)
        {
            thirdMay = third.maxAngularVelocity; // expect: PCS0938
            first.maxAngularVelocity *= 4;
            scaled = first.maxAngularVelocity;
        }
        if (ticks == 10)
        {
            first.maxAngularVelocity = -scaled / 2;
            first.maxAngularVelocity++;
            turnedOver = first.maxAngularVelocity;
            third.maxAngularVelocity = float.PositiveInfinity;
            endless = third.maxAngularVelocity;
        }
        placed.angularVelocity = new Vector3(0, 400, 0);
        if (ticks > 1) first.angularVelocity = new Vector3(0, 400, 0);
        if (ticks > 4) second.angularVelocity = new Vector3(0, 400, 0);
        if (ticks > 6) third.angularVelocity = new Vector3(0, 400, 0);
    }
}
