// A line of simulated code that reaches Unity's objects says where it goes (PCS0548): wrapped where it stands in
// `View(...)`, in an `[On<T>, Local]` method where it is in a handler, in a `[View]` where it shows the class's fields;
// and which methods call one that isn't the simulation's own entry. A raise of a C# event is the simulation's still.
// An effect made where the simulation passes, tested to be set, is one line whole: its field stays Unity's, as it is
// once the line is wrapped (no fix turns a field into an entity).
using System;
using PurrNet.Cheetah;
using UnityEngine;

public struct Bumped : IEvent { public int by; }

public partial class Apart : SimulatedIdentity
{
    public int bumps;
    public Animator animator;
    public Light lamp;
    public GameObject burst;
    public event Action<int> Bumps;

    [On<Bumped>]
    void OnBumped(Bumped bumped)
    {
        bumps += bumped.by;
        animator.SetTrigger("Bump"); // expect: PCS0548
        Bumps?.Invoke(bumps); // expect: PCS0921
        Glow();
        if (burst != null) // expect: PCS0548
        {
            var made = Instantiate(burst, transform.position, Quaternion.identity);
            made.transform.localScale = Vector3.one * bumps;
            Destroy(made, 1f);
        }
    }

    void Glow() => lamp.intensity = bumps; // expect: PCS0548
}
