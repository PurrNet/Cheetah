// A line that reaches Unity is a shown line, and a shown line never changes the simulation: one that also sets the
// simulation's state, changes the entity or calls the simulation is two lines, and is told which to move.
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public partial class Mixed : SimulatedIdentity
{
    public int health;
    public int shots;
    public List<int> scores = new List<int>();
    public Animator animator;
    public Slider bar;

    [Simulate]
    void Sets()
    {
        bar.value = health--; // expect: PCS0541
        animator.SetInteger("Shots", shots += 1); // expect: PCS0541
    }

    // The entity's own Transform is the simulation's
    [Simulate]
    void Moves() => transform.Translate(bar.minValue, 0, 0); // expect: PCS0541

    // A value of the simulation's changed where it is
    [Simulate]
    void Changes() => bar.maxValue = scores.Remove(3) ? 1 : 0; // expect: PCS0541

    // The simulation's own calls
    [Simulate]
    void Calls()
    {
        animator.SetBool("Paired", GetComponent<Answers>() != null); // expect: PCS0543
        bar.value = Reload(); // expect: PCS0543
        animator.SetInteger("Told", Tell.Others(entity)); // expect: PCS0543
    }

    int Reload()
    {
        shots = 0;
        return 6;
    }

    [Simulate] void Reloads() => health += Reload();
}

public static class Tell
{
    public static int Others(Entity from)
    {
        from.Send(new Hit { damage = 1 });
        return 1;
    }
}
