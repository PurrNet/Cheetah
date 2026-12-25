using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Made : SimulatedIdentity
{
    public int value;
    public Made() { value = 3; } // expect: PCS0503
}
