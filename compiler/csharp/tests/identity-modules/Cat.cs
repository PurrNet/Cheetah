using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A class works as a struct does. One of a list is taken out where it's changed, in the test of an `if` and under it too
[Serializable]
public class Claw
{
    public int uses;
    public Cooldown rest;

    public int Scratch(int times)
    {
        uses += times;
        return uses;
    }
}

public class Cat : SimulatedIdentity
{
    public Cooldown nap;
    public Leash leash;
    public int anger;
    public List<Claw> claws = new List<Claw>();

    [Simulate]
    void Step()
    {
        nap.Tick();
        if (nap.Use()) leash.Tick(this);
        foreach (var claw in claws)
        {
            claw.rest.Tick();
            if (claw.Scratch(1) > 3)
            {
                claw.Scratch(-3);
                if (claw.Scratch(1) > 2) claw.rest.Use();
            }
            claw.Scratch(1);
        }
        if (claws.Count > 1 && anger > 2)
        {
            if (claws[0].Scratch(1) > 2)
            {
                if (claws[1].Scratch(1) > 1) claws[0].Scratch(2);
                else claws[1].Scratch(2);
            }
        }
    }
}
