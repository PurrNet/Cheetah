// A coin: a trigger the ball falls through. Its OnTriggerEnter runs once, as the ball comes in, handed the ball's
// collider, whose tag and class are read as Unity's are; its OnTriggerExit once, as the ball leaves. The floor never
// sends it either: a trigger is sent only what comes into it.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Coin : SimulatedIdentity
{
    public int entered, left, byPlayer;
    public bool byBall;

    partial void Lost(Collider by);
    partial void Fell(RaycastHit on, int times);

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        entered += 1;
        if (other.CompareTag("Player"))
            byPlayer += 1;
        if (other.GetComponent<Ball>() != null)
            byBall = true;
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other)
    {
        left += 1;
        Lost(other); // It has no body, so C# leaves the call out
        if (Physics.Raycast(transform.position, Vector3.down, out var hit))
            Fell(hit, ++left); // ...and what it's handed
    }
}
