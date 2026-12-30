// A ball that falls through the coin onto the floor. Unity sends a trigger's messages to what comes into it too:
// its OnTriggerEnter runs as it comes into the coin. Its OnCollisionEnter, as it lands, hands the Collision on to a
// method of its own and to a struct's, as any value is, and goes through it as Unity 6000.0's Collision is gone through
// (its contacts).

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int coins, landings, points;
    public float rise;
    public Blow blow;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Player";
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.GetComponent<Coin>() != null)
            coins += 1;
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        landings += 1;
        Keep(collision);
        blow.Take(collision);
        foreach (ContactPoint contact in collision)
            points += 1;
    }

    // How fast the floor came at it: up, as fast as it fell
    void Keep(Collision collision)
    {
        rise = collision.relativeVelocity.y;
    }
}
