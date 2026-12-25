using PurrNet.Cheetah;
using UnityEngine;

// A message, unmarked, of a class written in parts: the fix writes one method's head, so it is told the mark, under
// Unity's name (says.expected)
public partial class Halves : SimulatedIdentity
{
    public int hp;

    void Awake()
    {
        hp = 3; // expect: PCS0506
    }
}

public partial class Halves
{
    public int shown;
}
