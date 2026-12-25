using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// The devices read in a lambda or a local function: a list's `Sort` and `ForEach` hand their
// lambda the method's, a chain's lambda, a lambda kept or handed on and a local function are handed none, and each
// says where to read them instead. A View's lambda is plain C#, this machine's devices, and nothing is said of it.
public partial class Readers : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public int n;

    [Simulate] void Sorted() => scores.Sort((a, b) => Input.GetKey(KeyCode.R) ? b.CompareTo(a) : a.CompareTo(b)); // expect: PCS0935
    [Simulate] void Each() => scores.ForEach(s => { if (Input.GetKey(KeyCode.E)) n += s; }); // expect: PCS0935
    [Simulate] void Chained() => n = scores.Where(s => Input.GetKey(KeyCode.W) && s > 2).Count(); // expect: PCS0550
    [Simulate] void Found() => n = scores.Find(s => Input.GetKey(KeyCode.F) && s > 1); // expect: PCS0550

    [Simulate]
    void Local() // expect: PCS0935
    {
        bool Held() => Input.GetKey(KeyCode.L); // expect: PCS0510
        if (Held()) n++;
    }

    [Simulate]
    void Kept()
    {
        Func<bool> held = () => Input.GetKey(KeyCode.Q); // expect: PCS0581
        if (held()) n++;
    }

    [Simulate] void Shown() => View(() => { if (Input.GetKey(KeyCode.Space)) Debug.Log("seen"); });
}
