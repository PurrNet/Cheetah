using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// `is` and `as` where no class of the game is under another: the class tested is the reference's own, so the test is
// whether there is one, and its name stands for the reference
public class Runner : SimulatedIdentity
{
    public Runner target;
    public Transform mark;
    public List<Runner> near = new List<Runner>();
    public int hp = 10;
    public int seen;

    [Simulate]
    void Named()
    {
        if (target is Runner other) other.hp -= 1; // expect: PCS0906
    }

    [Simulate]
    void NamedAnd()
    {
        if (target is Runner other && other.hp > 3) seen = other.hp; // expect: PCS0902
    }

    [Simulate]
    void Guard()
    {
        if (!(target is Runner other)) return;
        other.hp -= 1; // expect: PCS0906
    }

    [Simulate]
    void GuardNot()
    {
        if (target is not Runner other) return;
        other.hp -= 1; // expect: PCS0906
    }

    [Simulate]
    void Plain()
    {
        if (target is Runner) seen++; // expect: PCS0902
        if (target is not Runner) seen--; // expect: PCS0902
    }

    [Simulate]
    void Any()
    {
        if (target is { } other) seen += other.hp; // expect: PCS0902
    }

    [Simulate]
    void As()
    {
        var other = target as Runner;
        if (other != null) other.hp -= 1; // expect: PCS0906
    }

    [Simulate]
    void Rows()
    {
        foreach (var each in near)
        {
            if (each is not Runner other) continue;
            other.hp -= 1; // expect: PCS0906
        }
    }
}
