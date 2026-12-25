using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A component with a list in it: its state is no plain values, and a copy of it would copy the list.
public class Tag : SimulatedIdentity
{
    public int worth = 7;
    public int rank = 1;
    public List<int> seen = new List<int>();
}
