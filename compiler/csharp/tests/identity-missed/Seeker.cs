using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A use through a reference the C# didn't test is said where the reference names no entity, as Unity would throw
// there: its Get or Edit is marked `Expected(entity, "...")`, and purrc says it once for that line. A use the C#
// tested first says nothing.
public class Seeker : SimulatedIdentity
{
    public Health target;
    public Health spare;
    public List<Health> all = new List<Health>();
    public Transform mark;
    public int read, seen, peeked, taken, total, kept, children;
    public bool dead, sees;

    // ---- Untested: each marked ----

    [Simulate]
    void Reads() => read = target.hp; // expect: PCS0938

    [Simulate]
    void Changes() => target.hp -= 1; // expect: PCS0938

    [Simulate]
    void Calls() => target.Hurt(2); // expect: PCS0938

    [Simulate]
    void Gives()
    {
        taken = target.Take(1); // expect: PCS0938
    }

    [Simulate]
    void Peeks() => peeked = target.Peek(3); // expect: PCS0938

    [Simulate]
    void Property() => dead = target.IsDead; // expect: PCS0938

    [Simulate]
    void Before() => seen = target.Previous().hp; // expect: PCS0938

    [Simulate]
    void Elements()
    {
        foreach (var each in all)
            total += each.hp; // expect: PCS0938
    }

    [Simulate]
    void Chain() => read = target.next.hp; // expect: PCS0938

    // A test of another reference is no test of this one
    [Simulate]
    void Other()
    {
        if (spare == null) return;
        read = target.hp; // expect: PCS0938
    }

    // Assigned after its test: tested no more
    [Simulate]
    void Moved()
    {
        if (target == null) return;
        target = spare;
        read = target.hp; // expect: PCS0938
    }

    // A helper that something calls untested
    [Simulate]
    void CallsHelper() => Help();

    void Help() => kept = target.hp; // expect: PCS0938

    // What is done to another object, or asked of the ones under it
    [Simulate]
    void Destroys() => Destroy(target.gameObject); // expect: PCS0938

    [Simulate]
    void DestroysLater() => Destroy(target.gameObject, 2f); // expect: PCS0938

    [Simulate]
    void Hangs()
    {
        target.transform.SetParent(transform, false); // expect: PCS0938
        transform.SetParent(spare.transform, false); // expect: PCS0938
    }

    [Simulate]
    void Counts() => children = target.transform.childCount; // expect: PCS0938

    // ---- Tested: none marked ----

    // Unity's own Destroy and SetParent take a null without a word
    [Simulate]
    void Nulls()
    {
        Destroy(spare);
        transform.SetParent(mark, false);
        target?.transform.SetParent(transform, false);
    }

    // A test kept in a field, which no longer holds the tick the object is gone: no hint, and said then
    [Simulate]
    void Looks() => sees = target != null;

    [Simulate]
    void Acts()
    {
        if (sees) target.hp -= 1;
    }

    // What a list's own filter tested of each
    [Simulate]
    void Filters()
    {
        foreach (var each in all.Where(one => one != null && one.hp > 0)) total += each.hp;
        all.RemoveAll(one => one == null);
        foreach (var each in all) total += each.hp;
    }

    [Simulate]
    void Guard()
    {
        if (target == null) return;
        read = target.hp; // expect: PCS0902
        target.hp -= 1;
    }

    [Simulate]
    void GuardOr()
    {
        if (target == null || target.hp <= 0) return;
        target.Hurt(1);
    }

    [Simulate]
    void Inside()
    {
        if (target != null)
        {
            read = target.hp; // expect: PCS0902
            target.Hurt(1);
        }
    }

    [Simulate]
    void Unity()
    {
        if (target) read = target.hp;
    }

    [Simulate]
    void Else()
    {
        if (target == null) read = -1;
        else read = target.hp;
    }

    [Simulate]
    void And() => dead = target != null && target.IsDead;

    [Simulate]
    void Or() => dead = target == null || target.hp > 3;

    [Simulate]
    void Choice() => read = target != null ? target.hp : -1;

    [Simulate]
    void Maybe()
    {
        read = target?.hp ?? -1; // expect: PCS0902
        target?.Hurt(1);
    }

    [Simulate]
    void Given()
    {
        target ??= spare;
        read = target.hp; // expect: PCS0938
    }

    [Simulate]
    void Pattern()
    {
        if (target is not null) read = target.hp;
    }

    [Simulate]
    void Asked()
    {
        if (target.TryGetComponent(out Health health)) read = health.hp;
    }

    [Simulate]
    void Loop()
    {
        foreach (var each in all)
        {
            if (each == null) continue;
            total += each.hp;
        }
    }

    [Simulate]
    void PreviousTested()
    {
        var was = target.Previous();
        if (was == null) return;
        seen = was.hp;
    }

    // A helper every call of which tests first
    [Simulate]
    void CallsTested()
    {
        if (target != null) Tested();
    }

    void Tested() => kept = target.hp;
}
