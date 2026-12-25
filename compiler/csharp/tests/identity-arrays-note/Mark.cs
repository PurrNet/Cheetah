using System;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public struct Mark
{
    public int hits;
    public string label;

    public void Hit() => hits++;                  // mut void Hit()
}
