// A trigger that hears its Enter and its Stay, which counts both

using PurrNet.Cheetah;
using UnityEngine;

public class Listener : SimulatedIdentity
{
    public int enters, stays;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => enters += 1;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other) => stays += 1;
}
