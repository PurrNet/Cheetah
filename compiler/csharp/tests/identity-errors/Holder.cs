using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Holder : SimulatedIdentity
{
    public Body other;                  // A reference to another entity: Reaches.cs has what one refuses
    public SimulatedIdentity any; // expect: PCS0504
    public int count;
    public int Twice => count * 2;

    [Simulate]
    void Use() => count = Twice; // A property over its own fields is the component's own: Properties.cs has what isn't
}
