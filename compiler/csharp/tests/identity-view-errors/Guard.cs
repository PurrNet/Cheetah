// What `View(...)` refuses, each saying what to write instead: its lines not in a lambda,
// whether it waits for the server worked out as the game runs, a View inside one, and a lambda that would change the
// simulation, call it, or be handed text.
using UnityEngine;
using UnityEngine.UI;
using PurrNet.Cheetah;

public struct Struck : IEvent { public int amount; }

public partial class Guard : SimulatedIdentity
{
    public int hp = 10;
    public bool loud;
    public Animator animator;
    public Text label;

    void Flash() => animator.SetTrigger("Flash");

    [On<Struck>] void Hit(Struck s)
    {
        hp -= s.amount;
        View(verified: true, () => Flash());                       // expect: PCS0543
        View(Flash);                                               // expect: PCS0549
        View(verified: loud, () => animator.SetTrigger("Hit"));    // expect: PCS0549
        View(() => View(() => animator.SetTrigger("Hit")));        // expect: PCS0549
        View(() => hp = 0);                                        // expect: PCS0541
        View(() => Send(new Struck { amount = 1 }));               // expect: PCS0543
        View(() => GiveOwnership(default));                        // expect: PCS0543
        View(() => RemoveOwnership());                             // expect: PCS0543
    }
}
