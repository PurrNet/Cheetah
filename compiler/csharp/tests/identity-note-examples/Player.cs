using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Player : SimulatedIdentity
{
    // system (Controls input, mut Body body, with Player)
    [Simulate]
    void Steer(in Controls input, Body body) => body.velocity = input.move.normalized * 250;
}
