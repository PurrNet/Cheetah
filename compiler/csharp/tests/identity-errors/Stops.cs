using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Cancelling and stopping by a name (tests/identity-stops and identity-other-stops have what the simulation runs): a
// name is one of what the object's class invoked or one of its coroutines, written where the call is, and the object
// is the one itself.
public class Stops : SimulatedIdentity
{
    public int hp;
    public Stops other;

    void Bang() => hp -= 1;

    void Quiet() { }

    IEnumerator Fine()
    {
        yield return null;
    }

    [On<Hit>]
    void Asks(Hit hit)
    {
        string name = hp > 0 ? "Bang" : "Quiet";
        Invoke(nameof(Bang), 1);
        StartCoroutine(Fine());
        CancelInvoke(nameof(Bang));
        // A method nothing here invokes
        CancelInvoke(nameof(Quiet)); // expect: PCS0508
        if (IsInvoking(nameof(Quiet))) hp += 1; // expect: PCS0508
        // A name worked out while the game runs
        CancelInvoke(name); // expect: PCS0508
        if (IsInvoking(name)) hp += 1; // expect: PCS0508
        StopCoroutine(name); // expect: PCS0508
        // A name that is no coroutine's, and a coroutine made where it is stopped
        StopCoroutine(nameof(Bang)); // expect: PCS0508
        StopCoroutine(Fine()); // expect: PCS0508
        // A coroutine never started by its name, which a stop by its name doesn't find (in Unity either): a line that
        // would do nothing, refused, in a statement of its own as anywhere
        StopCoroutine(nameof(Fine)); // expect: PCS0508
        if (hp < 0) other.StopCoroutine(nameof(Fine)); // expect: PCS0508
        Halt();
        // Another object's: the same, and on the object as it is now
        other.CancelInvoke();
        if (other.IsInvoking(nameof(Quiet))) hp += 1; // expect: PCS0508
        other.StopCoroutine(nameof(Bang)); // expect: PCS0508
        other.StopCoroutine(name); // expect: PCS0508
        other.Previous().StopAllCoroutines(); // expect: PCS0508
        var order = new List<int> { 2, 1 };
        Sorting(order);
    }

    void Halt() => StopCoroutine(nameof(Fine)); // expect: PCS0508

    // A comparison handed to a sort stops nothing: it runs as often, and in whatever order, the sort asks. One that
    // only asks is no change
    void Sorting(List<int> order)
    {
        order.Sort((a, b) =>
        {
            StopCoroutine(nameof(Fine)); // expect: PCS0508
            return a.CompareTo(b);
        });
        order.Sort((a, b) =>
        {
            CancelInvoke(); // expect: PCS0508
            other.StopAllCoroutines(); // expect: PCS0508
            return b.CompareTo(a);
        });
        order.Sort((a, b) => IsInvoking() ? a.CompareTo(b) : b.CompareTo(a));
    }

    // A [View] is plain C#, which stops Unity's own coroutines of the object and none of the match's
    [View]
    void Shows()
    {
        other.StopAllCoroutines();
    }
}
