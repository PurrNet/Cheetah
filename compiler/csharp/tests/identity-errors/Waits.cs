using System.Collections;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's clock (coroutines, Invoke, Destroy with a time) is the match's, and this is what of it the simulation has
// nothing for: each once, with what to write.
public class Waits : SimulatedIdentity
{
    public int hp;
    public bool ready;
    public Shield shield;
    public Waits other;
    Coroutine routine;
    WaitForSeconds half;
    IEnumerator made; // expect: PCS0300

    bool Ready() => ready;

    // ---- what a coroutine waits by ----

    IEnumerator Frame()
    {
        if (ready) yield return new WaitForEndOfFrame(); // expect: PCS0508
    }

    // The test is lowered where it waits: a lambda of one expression
    IEnumerator Group()
    {
        yield return new WaitUntil(Ready); // expect: PCS0508
    }

    IEnumerator Block()
    {
        yield return new WaitWhile(() => { return ready; }); // expect: PCS0508
    }

    // A wait kept in a field is the constant it is made with, and this one is never given
    IEnumerator Cached()
    {
        yield return half; // expect: PCS0508
    }

    IEnumerator Anything()
    {
        yield return "soon"; // expect: PCS0508
    }

    IEnumerator Fine()
    {
        yield return null;
        hp += 1;
    }

    IEnumerator Slow(float seconds)
    {
        yield return new WaitForSeconds(seconds);
        hp += 1;
    }

    IEnumerator Steps(int n)
    {
        yield return null;
        hp += n;
    }

    // ---- what is no coroutine ----

    // An IEnumerator handed on has no statement to lower
    IEnumerator Kept() => Fine(); // expect: PCS0116

    IEnumerable<int> Numbers() // expect: PCS0300
    {
        if (ready) yield return 1; // expect: PCS0116
    }

    // Only a handler waits
    [Simulate]
    IEnumerator Tick() // expect: PCS0508
    {
        yield return null;
        hp += 1;
    }

    [Command]
    IEnumerator Ask([Sender] PlayerID sender = default) // expect: PCS0508
    {
        yield return null;
        hp += 1;
    }

    [View]
    IEnumerator Show() // expect: PCS0508
    {
        yield return null;
    }

    // Unity's own coroutine Start, unmarked, is plain C#
    IEnumerator Start()
    {
        yield return null;
        hp = 5; // expect: PCS0506
    }

    // (A coroutine that reaches another entity, and a method that starts one and does, lower: its task is handed the
    // match, as an [On<T>] method's is. tests/identity-coroutine-reach has each form, run.)

    // ---- starting and stopping ----

    [On<Hit>]
    void Starts(Hit hit)
    {
        StartCoroutine(Frame());
        StartCoroutine(Group());
        StartCoroutine(Block());
        StartCoroutine(Cached());
        StartCoroutine(Anything());
        StartCoroutine(Kept());
        foreach (int number in Numbers()) hp += number;
        // By a name: one Unity would fail to start while the game runs, and one worked out while it runs
        StartCoroutine("Fine");
        StartCoroutine(nameof(Slow), 2f);
        StartCoroutine(nameof(Slow), 2);
        StartCoroutine(nameof(Slow), 2.0);
        StartCoroutine(nameof(Steps), 2);
        StartCoroutine(nameof(Steps), 2.5f);
        StartCoroutine(nameof(Steps), 2L); // expect: PCS0508
        StartCoroutine(nameof(Steps), "2"); // expect: PCS0508
        StartCoroutine(nameof(Slow)); // expect: PCS0508
        StartCoroutine(nameof(Fine), 1); // expect: PCS0508
        StartCoroutine(nameof(Fine), Ready()); // expect: PCS0508
        StartCoroutine("Missing"); // expect: PCS0508
        StartCoroutine(nameof(Ready)); // expect: PCS0508
        StartCoroutine(hp > 0 ? "Fine" : "Frame"); // expect: PCS0508
        other.StartCoroutine(nameof(Fine)); // expect: PCS0508
        StartCoroutine(Slow(2f));
        other.StartCoroutine(Fine()); // expect: PCS0508
        StartCoroutine(other.Fine()); // expect: PCS0508
        Fine(); // expect: PCS0508
        routine = StartCoroutine(Fine());
        StopCoroutine(Fine()); // expect: PCS0508
        Hurt(1);
    }

    [On<Hit>]
    void Held(Hit hit)
    {
        IEnumerator held = Fine(); // expect: PCS0508
        StartCoroutine(held); // expect: PCS0508
        // Another object's coroutine: its own code, on its own line, kept in a field
        Coroutine kept = other.StartCoroutine(other.Fine()); // expect: PCS0508
        shield.StartCoroutine(other.Fine()); // expect: PCS0508
        other.Previous().StartCoroutine(other.Previous().Fine()); // expect: PCS0508
        hp += Bleed();
        hp += other.Bleed(); // expect: PCS0508
        StartCoroutine(Waiting());
    }

    // (A method that starts a coroutine is a plain function, which may return a value, and called on another object
    // it starts that object's: tests/identity-other-coroutines has both, run.)
    int Bleed()
    {
        StartCoroutine(Fine());
        return hp;
    }

    // Waiting for another object's coroutine would run it in this one, which is this object's
    IEnumerator Waiting()
    {
        yield return other.Fine(); // expect: PCS0508
        yield return other.StartCoroutine(other.Fine()); // expect: PCS0508
        yield return StartCoroutine(other.Fine()); // expect: PCS0508
    }

    // ---- Invoke ----

    void Bang() => hp -= 1;

    void Hurt(int by) => hp -= by;

    [On<Hit>]
    void Invokes(Hit hit)
    {
        string name = hp > 0 ? "Bang" : "Hurt";
        Invoke(nameof(Bang), 1);
        Invoke(name, 1); // expect: PCS0508
        Invoke("Missing", 1); // expect: PCS0508
        Invoke(nameof(Hurt), 1); // expect: PCS0508
        Invoke(nameof(Invokes), 1); // expect: PCS0508
        Invoke(nameof(Fine), 1); // expect: PCS0508
        other.Invoke(nameof(Bang), 1); // expect: PCS0508
        InvokeRepeating(nameof(Hurt), 1, 2); // expect: PCS0508
    }

    // ---- Destroy, later ----

    [On<Hit>]
    void Destroys(Hit hit)
    {
        Destroy(this, 2); // expect: PCS0512
        Destroy(shield, 2); // expect: PCS0512
    }
}
