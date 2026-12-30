using PurrNet.Cheetah;
using UnityEngine;

// Counts each message of its object's physics, and says the last ones in their order
public class Listener : SimulatedIdentity
{
    public int enters, stays, exits, cameIn, stayedIn, wentOut;
    public string said = "";

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) { enters++; said += "+"; }

    [On<Events.Touched>]
    void OnCollisionStay(Collision collision) { stays++; }

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) { exits++; said += "-"; }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) { cameIn++; said += "("; }

    [On<Events.Touched>]
    void OnTriggerStay(Collider other) { stayedIn++; }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) { wentOut++; said += ")"; }
}
