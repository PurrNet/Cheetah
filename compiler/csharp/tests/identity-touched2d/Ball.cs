// A ball that falls through the coin onto the floor. Its one handler hears both: the coin's trigger as it comes in
// (`t.trigger`), and the floor as it lands, how fast the floor came at it: up, as fast as it fell, and back along x
// as fast as the coin pushed it. The touch is handed on to a method of its own, as any value is, which reads its
// points.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int coins, landings, points;
    public float rise, drift;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Player";
    }

    [On<Events.Touched2D>]
    void OnTouched2D(Events.Touched2D t)
    {
        if (t.trigger)
        {
            coins += 1;
            return;
        }
        landings += 1;
        rise = t.relativeVelocity.y;
        drift = -t.relativeVelocity.x;
        Keep(t);
    }

    void Keep(Events.Touched2D t)
    {
        points = t.contacts.Length;
    }
}
