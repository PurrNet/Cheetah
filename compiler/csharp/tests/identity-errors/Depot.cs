using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A class of the game's that is no data (Lowerer.Data.cs) in a field of an identity, alone or in a collection
// (`Queue<Parcel>`): the object is plain C#'s own, no part of the component, and it is said as that, never as
// "Unity's own object", with the reason the simulation can't keep it as a value. An interface has no value to be.
public partial class Depot : SimulatedIdentity
{
    public Queue<Parcel> waiting = new Queue<Parcel>();
    public List<ICargo> cargo = new List<ICargo>();
    public Parcel one;
    public Depot next;
    public int built;

    // A property the simulation's code reads is the simulation's code
    public int Waiting => waiting.Count; // expect: PCS0510

    // What holds a Unity object too is Unity's: no struct makes it the simulation's
    public Dictionary<Parcel, GameObject> shownAs = new Dictionary<Parcel, GameObject>();
    public int Shown => shownAs.Count; // expect: PCS0510

    [Simulate]
    void Build()
    {
        built += Waiting;
        built += Shown;
        // A line that reaches a plain object the class holds is refused where it stands, with the struct to write
        // (the shown lines' PCS0547)
        if (one.weight > 2) built += 1; // expect: PCS0547
        if (cargo.Count > 2) built += 1; // expect: PCS0547
        var first = waiting.Peek(); // expect: PCS0547
        var held = cargo[0]; // expect: PCS0547
        // What a plain object answered is no answer of Unity's: the class to make a struct, and for an interface
        // (which has no struct to be) the field to keep its values in
        built += first.weight; // expect: PCS0542
        built += held.Weight; // expect: PCS0542
    }

    // Set where the identity is made: it is no part of the component the simulation makes
    [Simulate]
    void Grow()
    {
        if (built == 3) Spawn(new Depot { one = null }); // expect: PCS0510
    }
}

// A class that is no data, since it derives from another that has a property each class answers its own way
// (Datas.cs has each reason a class is none; one that is data is kept as a value, and tests/identity-data has what
// runs)
public abstract class Freight
{
    public int weight;
    public abstract int Size { get; }
}

public class Parcel : Freight
{
    public override int Size => weight;
}

public interface ICargo
{
    int Weight { get; }
}
