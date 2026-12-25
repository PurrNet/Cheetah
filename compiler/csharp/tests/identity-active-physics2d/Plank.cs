using PurrNet.Cheetah;
using UnityEngine;

// Turns itself off in its third tick, and hears its exit from the ground as Unity's 2D physics sends it
public class Plank : SimulatedIdentity
{
    public int ticks, enters, exits;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 3)
            gameObject.SetActive(false);
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) => enters += 1;

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => exits += 1;
}
