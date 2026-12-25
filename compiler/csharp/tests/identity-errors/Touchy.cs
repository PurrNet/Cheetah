using PurrNet.Cheetah;
using UnityEngine;

// A handler of a touch event under a name of its own is handed the event, not Unity's Collider or Collision: the
// refusal says to name it after Unity's message or to take the event (not the object's own collider)
public class Touchy : SimulatedIdentity
{
    public int hits;

    [On<Events.Touched2D>]
    void Touch(Collider2D other) { hits += 1; } // expect: PCS0017

    [On<Events.Touched2D>]
    void Bump(Collision2D hit) { hits += 1; } // expect: PCS0017

    [On<Events.Parted2D>]
    void Leave(Collider2D other) { hits -= 1; } // expect: PCS0017

    [On<Events.Touched>]
    void Touch3(Collider other) { hits += 1; } // expect: PCS0017

    [On<Events.Parted>]
    void Bump3(Collision hit) { hits += 1; } // expect: PCS0017

    [On<Events.Hit2D>]
    void Struck(Collision2D hit) { hits += 1; } // expect: PCS0017
}
