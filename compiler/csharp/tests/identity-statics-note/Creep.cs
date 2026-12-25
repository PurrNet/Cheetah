using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Creep : SimulatedIdentity
{
    public static List<Creep> All = new List<Creep>();
    public int health = 10;
    public Vector3 at;

    void OnEnable() => All.Add(this);             // Unity's messages: each machine's own list, for plain C#
    void OnDisable() => All.Remove(this);
}
