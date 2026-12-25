using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[Serializable]
public class Slot
{
    public int count;
    public string item = "";

    public void Take(int amount) => count -= amount;   // mut void Take(int amount)
}
