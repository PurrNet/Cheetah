// What Unity answers is this machine's, and the simulation can't read it: a line that hands it to the simulation, or
// lets it decide what the simulation does next, is refused with the ways the simulation can have such a thing.
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public partial class Answers : SimulatedIdentity
{
    public int health;
    public float charge;
    public Animator animator;
    public Slider bar;

    [Simulate]
    void Step()
    {
        charge = bar.value; // expect: PCS0542
        if (animator.GetBool("Stunned"))
            health -= 1; // expect: PCS0542
        health += Bonus();
        Guarded();
        Loop();
        Local();
    }

    // Handed back to the simulation
    int Bonus()
    {
        return animator.GetInteger("Bonus"); // expect: PCS0542
    }

    // Leaving on what Unity answered: the lines after it are the simulation's
    void Guarded()
    {
        if (animator.GetBool("Shielded"))
            return; // expect: PCS0542
        health -= 1;
    }

    void Loop()
    {
        for (int i = 0; i < 3; i++)
        {
            if (bar.value > i)
                break; // expect: PCS0542
            health += 1;
        }
    }

    // A local a shown line makes is the plain half's
    void Local()
    {
        var shown = bar.value;
        charge += shown; // expect: PCS0542
    }
}
