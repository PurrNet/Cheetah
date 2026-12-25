using PurrNet.Cheetah;
using UnityEngine;

// A puff of the simulation's: an entity, where the Inspector's prefab has one
public class Ember : SimulatedIdentity
{
    public int age;

    [Simulate] void Age() => age += 1;
}
