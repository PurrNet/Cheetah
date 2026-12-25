using System;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Siren : SimulatedIdentity
{
    public int level;
    public event Action<Siren> Rang;
    public event Action<int> Echoed;
    public static event Action<int> Everywhere;
    public event Func<int> Asked;

    [On<Events.Spawned>]
    void Start()
    {
        Echoed += Again; // expect: PCS0582
        Everywhere += Spread; // expect: PCS0582
    }

    [Simulate]
    void Ring()
    {
        level += 1;
        Rang?.Invoke(this); // expect: PCS0923 PCS0936
        Echoed?.Invoke(level); // expect: PCS0923
        Everywhere?.Invoke(level); // expect: PCS0923
        Asked?.Invoke(); // expect: PCS0923
    }

    // This machine's code (a [View] is plain C#): the methods subscribed are the match's
    [View]
    void Show()
    {
        Rang?.Invoke(this); // expect: PCS0506
    }

    // Raises its own event again, for the object that raises it: no end
    void Again(int at)
    {
        level += at;
        Echoed?.Invoke(at); // expect: PCS0920
    }

    static void Spread(int at)
    {
        Louder(at);
    }

    static void Louder(int at)
    {
        Everywhere?.Invoke(at + 1);
    }

    // Raised in plain C# alone: the method the simulation subscribed (`Listener.Toll`) is said nowhere else
    public event Action<int> Tolled;

    // Plain C#: nothing the simulation runs calls it, and its raise calls plain C#'s listeners alone
    public void Sound()
    {
        Tolled?.Invoke(1); // expect: PCS0506
    }

    // A message Unity sends on this machine
    void OnMouseDown()
    {
        Rang?.Invoke(this); // expect: PCS0506
    }
}
