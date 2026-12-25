// A ball that falls through the coin onto the floor. Unity sends a trigger's messages to what comes into it too:
// its OnTriggerEnter2D runs as it comes into the coin, and not as it lands, which is no trigger's touch. Its
// OnCollisionEnter2D, as it lands, hands the Collision2D on to a method of its own, as any value is, and counts its
// contacts one by one.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int triggers, coins, landings, points;
    public float rise;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Player";
    }

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        triggers += 1;
        if (other.GetComponent<Coin>() != null)
            coins += 1;
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        landings += 1;
        Keep(collision);
        for (int i = 0; i < collision.contactCount; i++)
            points += 1;
    }

    // How fast the floor came at it: up, as fast as it fell
    void Keep(Collision2D collision)
    {
        rise = collision.relativeVelocity.y;
    }
}
