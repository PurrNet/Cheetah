using PurrNet.Cheetah;
using UnityEngine;

// What the plank rests on: it hears the exit as the plank goes off, and the enter again as it is back
public class Ground : SimulatedIdentity
{
    public int enters, exits;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) => enters += 1;

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => exits += 1;
}
