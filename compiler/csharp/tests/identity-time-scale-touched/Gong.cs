using PurrNet.Cheetah;
using UnityEngine;

public class Gong : SimulatedIdentity
{
    public float rung;

    [On<Events.Touched>]
    void Bump(Events.Touched touched)
    {
        rung += Match.deltaTime;
    }
}
