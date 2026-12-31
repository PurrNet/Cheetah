using PurrNet.Cheetah;
using UnityEngine;

// Its words are the tick's, which neither a property has nor plain C#: both are said
public struct Late
{
    public int by;
    public override string ToString() => $"late by {Match.tick - by}"; // expect: PCS0588 PCS0946
}

// ...and where the mouse is comes with the player's input, which a property isn't handed either
public struct Aim
{
    public int shots;
    public string Words() => $"{shots} at {Input.mousePosition}";
}

public class Lates : SimulatedIdentity
{
    public Late late;
    public Aim aim;

    string Words => $"<{late}>"; // expect: PCS0521
    string Aimed => aim.Words(); // expect: PCS0521

    [Simulate]
    void Run() => Debug.Log(Words + Aimed);
}
