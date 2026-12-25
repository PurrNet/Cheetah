// A View is sent by the simulation as it passes the line. A method this machine's code also runs has nothing to send
// it: a view sends nothing.
using PurrNet.Cheetah;
using UnityEngine;

public partial class Reached : SimulatedIdentity
{
    public int health;
    public Animator animator;

    [Simulate]
    void Step()
    {
        health -= 1;
        Flash();
    }

    // (A static view stays the simulation's local code; a class's own [View] is plain C#, and calls `Flash` as C#)
    [View, Native]
    static void Draw()
    {
        foreach (var reached in FindAll<Reached>()) reached.Flash();
    }

    void Flash() => View(() => animator.SetTrigger("Flash")); // expect: PCS0546
}
