using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[Serializable]
public class Wave
{
    public int count;
    public float rate = 1f;                       // an initializer is the value's default
    public string title = "wave";
}
