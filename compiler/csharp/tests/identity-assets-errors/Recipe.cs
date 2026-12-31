// What the simulation's code can't do with a ScriptableObject of the game's (identity-assets has what it can), and
// what each message says to write instead (says.expected holds the advice): change an asset, read what the build
// doesn't hold of one, make, copy or load one while the game runs, or name one of a class no asset can be of.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

[System.Serializable]
public struct Stats
{
    public int hp;
}

[System.Serializable]
public class Wave                       // Holds code: no value of the simulation's
{
    public int count;
    public UnityEngine.Events.UnityAction done;
}

public class Recipe : ScriptableObject
{
    public int amount;
    public List<int> parts;
    public Stats stats;
    public Wave[] waves;                    // A class that is no data: no row holds it
    public Dictionary<int, int> table;      // Unity doesn't save it
    [System.NonSerialized] public int uses; // Nor this
    public int Spent { get; set; }          // Nor an auto-property
    public Sprite icon;                     // Unity's own

    public void Use()
    {
        amount--; // expect: PCS0564
    }
}

public abstract class Card<T> : ScriptableObject
{
    public int power;
}

public class Spell : Card<int> { } // expect: PCS0565

public abstract class Charm : ScriptableObject // expect: PCS0565
{
    public int power;
}
