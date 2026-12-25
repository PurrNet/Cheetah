// A static method of the game's that reaches another object's 2D body, through a GameObject it is handed and through a
// reference: physics is the simulation's own, so the method is lowered as any (it isn't plain C#, and a call of it is
// no shown line). A climber that falls below the floor loses a life and is sent back above the last beacon, stopped

using PurrNet.Cheetah;
using UnityEngine;

public class Beacon : SimulatedIdentity
{
    public static Beacon last;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        last = this;
    }

    public static void SendBack(GameObject who)
    {
        Vector3 at = last != null ? last.transform.position : Vector3.zero;
        who.transform.position = at + Vector3.up; // expect: PCS0903
        PurrRigidbody2D body = who.GetComponent<PurrRigidbody2D>();
        if (body != null)
            body.velocity = Vector2.zero;
    }

    public static void Stop(Climber who)
    {
        var body = who.GetComponent<PurrRigidbody2D>();
        if (body != null)
            body.angularVelocity = 0f;
    }
}
