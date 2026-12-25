using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Plain : SimulatedIdentity
{
    public int hp;
    [Local] public float shown;

    [Simulate]
    void Tick() => Hurt(1);

    // The simulation's: Tick calls it
    public void Hurt(int by) => hp -= by;

    // Nothing the simulation runs calls it: what a button calls
    public void Refill() => hp = 100; // expect: PCS0506

    [Command]
    void Heal(int amount, [Sender] PlayerID sender = default) => hp += amount;

    // Unity's authoring messages set what the entity starts with
    void Reset() => hp = 50;

    void Update()
    {
        shown = hp; // This machine's field, written from what the simulation holds: fine
        hp -= 1; // expect: PCS0506
        Hurt(1); // expect: PCS0506
        Tick(); // expect: PCS0507
        Heal(1); // A command is how plain C# asks: left as the call
    }
}
