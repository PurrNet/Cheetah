// What a NavMeshObstacle's code can't say in simulated code, each with what to write.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Wrong : SimulatedIdentity
{
    public NavMeshObstacle gate;
    public Vector3 wide;
    public bool on;

    // How fast it moves is what the match works out
    [Simulate]
    void Goes(NavMeshObstacle mine)
    {
        mine.velocity = Vector3.forward; // expect: PCS0533
        mine.velocity += Vector3.forward; // expect: PCS0533
    }

    [Simulate]
    void Both(NavMeshObstacle mine)
    {
        on = mine.isActiveAndEnabled; // expect: PCS0533
    }

    // There's none without an object it's on
    [Simulate]
    void Made()
    {
        var made = new NavMeshObstacle(); // expect: PCS0533
    }

    [Simulate]
    void InPlace(NavMeshObstacle mine)
    {
        if ((mine.size = wide) == Vector3.one) on = false; // expect: PCS0533
    }

    // As it was at the start of the tick, which is past
    [Simulate]
    void Before()
    {
        on = gate.Previous().enabled;
        gate.Previous().enabled = false; // expect: PCS0528
    }

    // What a machine shows reads the match's obstacle and changes nothing of it
    [View]
    void Shows(NavMeshObstacle mine)
    {
        mine.enabled = false; // expect: PCS0553
    }

    [View]
    void Sizes(NavMeshObstacle mine)
    {
        mine.size = wide; // expect: PCS0553
    }

    [View]
    void Opens()
    {
        gate.enabled = false; // expect: PCS0553
    }

    [View]
    void Gives()
    {
        Navigation.SetObstacle(this, new Navigation.Obstacle()); // expect: PCS0553
    }
}
