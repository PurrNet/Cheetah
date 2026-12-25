// A class whose fields were renamed after Unity saved Assets/Renamed.prefab and Assets/Renames.unity: the files have
// the names of ../../Renamed.v1.cs.txt, which [FormerlySerializedAs] says here, and no value of the field added since.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

[Serializable]
public struct Step
{
    [FormerlySerializedAs("was")] public int now;
    public int kept;
}

public class Renamed : SimulatedIdentity
{
    [FormerlySerializedAs("olderName"), FormerlySerializedAs("oldName")] public int newName = 1;
    [FormerlySerializedAs("pace")] public float speed;
    public Step step;
    [FormerlySerializedAs("trail")] public List<Step> steps;
    public int added = 7; // Unity has no value of it in a file saved before it was written
}
