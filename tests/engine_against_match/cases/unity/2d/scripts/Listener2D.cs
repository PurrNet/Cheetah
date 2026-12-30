using PurrNet.Cheetah;
using UnityEngine;

// Counts each message of its object's 2D physics, and says the last ones in their order
public class Listener2D : SimulatedIdentity
{
    public int enters, stays, exits, cameIn, stayedIn, wentOut;
    public string said = "";

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) { enters++; said += "+"; }

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision) { stays++; }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) { exits++; said += "-"; }

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other) { cameIn++; said += "("; }

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other) { stayedIn++; }

    [On<Events.Parted2D>]
    void OnTriggerExit2D(Collider2D other) { wentOut++; said += ")"; }
}
