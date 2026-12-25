// What a [ViewCall] refuses, each saying what to write instead: a declaration that can't
// be one, a parameter a call can't carry, a body that would change the simulation, and a call where none can be sent.
using System.Threading.Tasks;
using UnityEngine;
using PurrNet.Cheetah;

public struct Struck : IEvent { public int amount; }

public struct Wound { public int depth; public float bleed; }

public class Hud : MonoBehaviour
{
    [ViewCall] public void Flash() { }                             // expect: PCS0554
}

public partial struct Tally
{
    [ViewCall] public static void Count(int n) { }                 // expect: PCS0554
}

public partial class Warden : SimulatedIdentity
{
    public int hp = 10;
    public Warden other;
    public Animator animator;

    protected virtual void Unmarked() { }

    [ViewCall] protected virtual void Marked() { }

    [ViewCall, Simulate] void Both() { }                           // expect: PCS0554
    [ViewCall, On<Struck>] void Heard(Struck s) { }                // expect: PCS0554
    [ViewCall] int Asked() => 1;                                   // expect: PCS0554
    [ViewCall] async Task Waited() { await Task.Yield(); }         // expect: PCS0554
    [ViewCall] void Typed<T>(T value) { }                          // expect: PCS0554
    [ViewCall] void Back(ref int amount) { }                       // expect: PCS0554
    [ViewCall] void Out(out int amount) { amount = 0; }            // expect: PCS0554
    [ViewCall] void Many(params int[] amounts) { }                 // expect: PCS0554
    [ViewCall] void Met(Warden who) { }                            // expect: PCS0554
    [ViewCall] void Cut(Wound wound) { }                           // expect: PCS0554
    [ViewCall] void Listed(int[] amounts) { }                      // expect: PCS0554

    [ViewCall] void Heals() => hp = 10;                            // expect: PCS0506
    [ViewCall] void Sends() => Send(new Struck { amount = 1 });    // expect: PCS0553
    [ViewCall] void Ends() => Destroy(gameObject);                 // expect: PCS0532
    [ViewCall] void Fine(int amount) => animator.SetInteger("Hit", amount);
    [ViewCall] void Chained() => Fine(2);                          // a [ViewCall] calls another as plain C#

    [On<Struck>] void Hit(Struck s)
    {
        hp -= s.amount;
        Fine(s.amount);
        Chained();
        Marked();
        int played = Asked();
        Waited();
    }

    [View, Native] void Drawn() => Fine(hp);                       // expect: PCS0546
}
