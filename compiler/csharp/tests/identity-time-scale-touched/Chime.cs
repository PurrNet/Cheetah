using PurrNet.Cheetah;
using UnityEngine;

public class Chime : SimulatedIdentity
{
    public float rung;

    [On<Events.Touched>]
    void OnTouched(Events.Touched touched)
    {
        rung += Match.deltaTime;
    }
}
