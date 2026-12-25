using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Where a span of the marked begins and how far along it is: a struct of the game's, whose `At` reads both
public struct Span
{
    public int from, along;

    public int At => from + along;
}

// Each case of the rule once: where several reads of one reference are one, and each thing that keeps them apart.
public class Reader : SimulatedIdentity
{
    public Enemy target;
    public Enemy other;
    public Enemy walker;
    public List<Enemy> marked = new List<Enemy>();
    public int cursor;
    public bool flag;
    public int bumps;
    public float least;
    public int pick;
    public int spot;
    public Vector3 slot;
    public Span span;
    public int a, raw;

    public float tested;
    public float armed;
    public float behind;
    public float changed;
    public float moved;
    public float stepped;
    public float called;
    public float asked;
    public float both;
    public float chained;
    public float before;
    public float looped;
    public float left;
    public float kept;
    public float picked;
    public float turned;
    public float logged;
    public float slotted;
    public float spanned;
    public float lettered;

    // The three enemies of the scene, each the next of the one before
    [On<Events.EarlySpawned>]
    void Made(Events.EarlySpawned spawned)
    {
        marked.Add(target);
        marked.Add(other);
        marked.Add(other.next); // expect: PCS0938
    }

    // A test's read is sure to run, so it and its body's are one
    [Simulate]
    void InATest()
    {
        if (target.health > 0) tested = target.armor; // expect: PCS0938
    }

    // Either arm reads and neither is sure to: as written, and one of the two is made
    [Simulate]
    void InArms()
    {
        if (flag) armed = target.health; // expect: PCS0938
        else armed = target.armor;
    }

    // Behind `&&` nothing is sure to run: as written
    [Simulate]
    void Behind()
    {
        if (target != null && target.health > 5 && target.armor > 1) behind = 1;
    }

    // A change of the entity between two reads: the second is read again
    [Simulate]
    void Changed()
    {
        float was = other.level; // expect: PCS0902 PCS0938
        other.level += 1;
        changed = was + other.level; // expect: PCS0902
    }

    // The reference set between: the second read is of another entity
    [Simulate]
    void Moved()
    {
        float first = walker.health; // expect: PCS0938
        walker = walker.next;
        moved = first + walker.health;
    }

    // What says which entity changed between: the same
    [Simulate]
    void Stepped()
    {
        if (marked.Count == 0) return;
        float first = marked[cursor].health; // expect: PCS0938
        cursor = (cursor + 1) % marked.Count;
        stepped = first + marked[cursor].health;
    }

    // A call between that changes something: read again
    [Simulate]
    void Called()
    {
        float first = target.health; // expect: PCS0938
        Bump();
        called = first + target.health;
    }

    // A call between that only works a value out: one read
    [Simulate]
    void Asked()
    {
        float first = target.health; // expect: PCS0938
        float most = Most(first);
        asked = most + target.armor;
    }

    // What a called method reads to say which entity changed between: the same, though the read's words don't name it
    [Simulate]
    void Picked()
    {
        if (marked.Count == 0) return;
        float first = Current().health; // expect: PCS0938
        pick = (pick + 1) % marked.Count;
        picked = first + Current().health;
    }

    Enemy Current() => marked[pick];

    // A part of a vector that says which entity changed between: the same
    [Simulate]
    void Slotted()
    {
        if (marked.Count == 0) return;
        float first = marked[(int)slot.x].health; // expect: PCS0938
        slot.x = ((int)slot.x + 1) % marked.Count;
        slotted = first + marked[(int)slot.x].health;
    }

    // A field of a struct of the game's that says which entity changed between: the struct is what its other
    // members read (`span.At`), so the same
    [Simulate]
    void Spanned()
    {
        if (marked.Count == 0) return;
        span.from = 0;
        float first = marked[span.At].health; // expect: PCS0938
        span.from = 1;
        spanned = first + marked[span.At].armor;
    }

    // An `if` that changes which entity it is and then reads it: what the `if` reads is its own
    [Simulate]
    void Turned()
    {
        if (marked.Count == 0) return;
        float first = marked[spot].health; // expect: PCS0938
        if (first > 0)
        {
            spot = (spot + 1) % marked.Count;
            turned = marked[spot].health;
        }
        turned += first;
    }

    // A log between the reads changes nothing: one read
    [Simulate]
    void Logged()
    {
        float first = target.health; // expect: PCS0938
        if (first < 0) UnityEngine.Debug.Log(first);
        logged = first + target.armor;
    }

    void Bump() => bumps += 1;

    float Most(float value) => Mathf.Max(value, least);

    // Two references are two entities: each is read once, over both statements
    [Simulate]
    void Both()
    {
        both = target.health + other.health; // expect: PCS0938
        both += target.armor + other.armor;
    }

    // The entity a reference's field names
    [Simulate]
    void Chained()
    {
        chained = target.next.health + target.next.armor; // expect: PCS0938
    }

    // As the tick started
    [Simulate]
    void Before()
    {
        before = target.Previous().health; // expect: PCS0938
        before += target.Previous().armor;
    }

    // A loop's step reads once, each time round: a loop is not looked across
    [Simulate]
    void Looped()
    {
        looped = 0;
        for (int step = 0; step < 3; step++)
            looped += target.health * step + target.armor; // expect: PCS0938
    }

    // A way out between the reads: one read, made where the first is
    [Simulate]
    void Left()
    {
        float health = target.health; // expect: PCS0938
        if (health <= 0) return;
        left = health + target.armor + target.level;
    }

    // A value of this entity's set between: nothing of the target's, one read
    [Simulate]
    void Kept()
    {
        kept = target.health; // expect: PCS0938
        least = target.armor;
        kept += target.level;
    }

    // ...whatever the field's letters: `a` and `raw` are fields of the class and no part of a vector, one read
    [Simulate]
    void Lettered()
    {
        lettered = target.health; // expect: PCS0938
        a = 3;
        raw = a + 1;
        lettered += target.armor;
    }
}
