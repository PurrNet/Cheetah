using PurrNet.Cheetah;
using UnityEngine;

// A touch reads what Unity hands it: nothing is said
public class Bell : SimulatedIdentity
{
    public int rung;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) { rung += 1; }
}
