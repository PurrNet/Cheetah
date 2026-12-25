// A trigger that hears its Enter and its Stay, which counts both

using PurrNet.Cheetah;
using UnityEngine;

public class Listener : SimulatedIdentity
{
    public int enters, stays;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other) => enters += 1;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other) => stays += 1;
}
