// Arrays, as a Unity script has them: set in the Inspector, read by `.Length`, an index and `foreach`, made with
// `new`. Each is a list where the simulation keeps it; one with its length said stays a fixed array.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

[Serializable]
public class Wave
{
    public int count;
    public float rate = 1f;
    public int[] bonus = new int[0];
}

[Serializable]
public struct Mark
{
    public int n;
    public string label;

    public void Bump()
    {
        n++;
    }
}

public class Lanes : SimulatedIdentity
{
    public Wave[] waves;
    public Transform[] waypoints;
    public int[] costs = { 10, 20, 30 };
    public float[] weights = new float[4];
    public string[] names = new[] { "a", "b" };
    public Mark[] marks = new Mark[2];
    [Length(3)] public int[] fixedLanes;
    [Length(2)] public Mark[] pair;
    int[] counts;
    public int index;
    public int total;
    public Vector3 at;

    // An array made with its length: that many elements, each the type's zero
    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        counts = new int[costs.Length];
        // A fixed array made anew is its elements made zero: its length is its own
        fixedLanes = new int[3];
    }

    [Simulate] public void OnTick()
    {
        if (index >= waves.Length) return;
        Wave wave = waves[index];
        total += wave.count + costs[index % costs.Length];
        foreach (int cost in costs)
            total += cost;
        foreach (int extra in wave.bonus)
            total += extra;
        for (int i = 0; i < counts.Length; i++)
            counts[i] += i + 1;
        if (waypoints.Length > 0)
            at = waypoints[index % waypoints.Length].position; // expect: PCS0938
        // An array's element is the element itself: a struct's own method and its text change the array's
        marks[0].Bump();
        marks[1].label = names[index % names.Length];
        marks[1].n += 2;
        fixedLanes[index % fixedLanes.Length] += 1;
        weights[index] += wave.rate;
        // Written out and only read by index: a fixed array of the method's own
        int[] steps = { 1, 2, 4 };
        total += steps[index % steps.Length];
        foreach (int step in steps)
            total += step;
        // A fixed array's element is the element itself too, a field's and a local's
        pair[0].Bump();
        pair[1].label = "p";
        Mark[] two = { new Mark { n = 5 }, new Mark() };
        two[0].Bump();
        two[1].label = "q";
        total += two[0].n + two[1].label.Length;
        index++;
    }
}
