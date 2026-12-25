using PurrNet.Cheetah;
using UnityEngine;

// A class above another, whose messages are written for each class: nothing is said
public class Unit : SimulatedIdentity
{
    public int hp;

    [On<Events.Spawned>]
    protected virtual void Start() { hp = 10; }
}
