// A coin: a trigger the ball falls through. Its OnTriggerEnter2D runs once, as the ball comes in, handed the ball's
// collider, whose tag and class are read as Unity's are; its OnTriggerExit2D once, as the ball leaves. The floor never
// sends it either: a trigger is sent only what comes into it.

using PurrNet.Cheetah;
using UnityEngine;

public class Coin : SimulatedIdentity
{
    public int entered, left, byPlayer;
    public bool byBall;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        entered += 1;
        if (other.CompareTag("Player"))
            byPlayer += 1;
        if (other.GetComponent<Ball>() != null)
            byBall = true;
    }

    [On<Events.Parted2D>]
    void OnTriggerExit2D(Collider2D other)
    {
        left += 1;
    }
}
