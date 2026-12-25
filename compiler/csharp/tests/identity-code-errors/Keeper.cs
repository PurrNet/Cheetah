using System;
using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A class of the game's data with a method of its own
public class Plain
{
    public int uses;
    public void Use() { uses += 1; }
}

// Code kept in fields that the simulation can't know, or can't call where it is called
public class Keeper : SimulatedIdentity
{
    public static Action shared;
    public Action onDone;
    public Action other;
    public Action onRing;
    public Func<int, int> scale;
    public Action looped;
    public Action fading;
    public int count;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        onRing += Count;
        onRing += Count;
        // Where the code comes from is no method or lambda of the simulation's
        onDone = shared; // expect: PCS0583
        var plain = new Plain();
        other = plain.Use; // expect: PCS0583
        scale = System.Math.Abs; // expect: PCS0583
        var todo = new List<Action>(); // expect: PCS0583
        onDone = todo[0]; // expect: PCS0583
        // A lambda that takes a local written after it
        int step = 1;
        onDone = () => count += step; // expect: PCS0580
        step = 2;
        // Code that calls itself on every path
        looped = Again; // expect: PCS0582
        // A method that starts a coroutine
        fading = StartFade; // expect: PCS0581
    }

    [Simulate] public void OnTick()
    {
        // Two fields of code compared: which method each holds is no C# delegate
        if (onDone == other) // expect: PCS0583
            count += 1;
        // A Func's result where it is null
        int scaled = scale?.Invoke(2) ?? 0; // expect: PCS0583
        count += scaled;
        // A list `+=` adds to, handed on as one value
        onRing?.Invoke(); // expect: PCS0936
        Later(onRing); // expect: PCS0583
        looped();
        fading();
    }

    [View]
    void Show()
    {
        onDone(); // expect: PCS0506
    }

    void Count() { count += 1; }
    void Later(Action then) { then(); }
    void Again() { looped(); }
    void StartFade() { StartCoroutine(Fade()); }
    IEnumerator Fade() { yield return null; }
}
