// What making an entity the Unity way refuses (identity-prefabs has what it takes): what names no prefab the
// simulation keeps makes none, a prefab is no entity to read or change, and an entity made this tick is not there
// until the tick ends.

using System.Collections.Generic;
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A class that is no data the simulation keeps: it derives from another, which has a property each class answers its
// own way (one that is such data keeps a prefab as a struct does: identity-kept-prefabs)
public class Offer
{
    public int cost;
    public virtual int Price => cost;
}

[System.Serializable]
public class Choice : Offer
{
    public Shield shieldPrefab;
    public override int Price => cost + 1;
}

public class Makes : SimulatedIdentity
{
    public Shield shieldPrefab;         // Passed to Instantiate below: a prefab, which names no entity
    public Body bodyPrefab;

    public ParticleSystem sparks;
    public GameObject[] effects;

    public static Shield shared;
    public Choice choice;
    [Local] public Shield minePrefab; // expect: PCS0529
    public int count;

    [Simulate]
    void Copies()
    {
        Instantiate(shieldPrefab);
        Instantiate(bodyPrefab, transform.localPosition, Quaternion.identity);
        Instantiate(minePrefab);
    }

    // An entity is no prefab: the simulation copies none
    [Simulate]
    void Clones()
    {
        foreach (var each in FindAll<Shield>()) Instantiate(each); // expect: PCS0523
    }

    [Simulate]
    void Twin() => Instantiate(gameObject); // expect: PCS0523

    // ...and neither is the code's own, in a method another calls
    [Simulate]
    void Selves() => Again();

    void Again() => Instantiate(this); // expect: PCS0523

    // One of Unity's own components is an effect, which the simulation doesn't make: written in `View(...)`, where
    // nothing else of the simulation's names the field (identity-effects). This one's is set by the lines below, so it
    // isn't told
    [Simulate]
    void Effect() => Instantiate(sparks, transform.localPosition, Quaternion.identity); // expect: PCS0523

    // ...and so is an object only Unity is asked of, written in `View(...)` where it is made from a field of the
    // class's own: an element of one isn't told
    [Simulate]
    void Shows()
    {
        var made = Instantiate(effects[0]); // expect: PCS0523
        View(() => made.GetComponent<ParticleSystem>().Play()); // expect: PCS0544
    }

    // ...and an effect's field tested on a line of the simulation's, which keeps no such field (only Unity knows
    // whether it is set): told at the test, the effect's line to write, and the class to type a spawn's field as. (What
    // it makes is asked Unity's: one asked nothing would be the Inspector's to decide, which the simulation tests.)
    public GameObject blastEffect;
    public AudioSource boom;

    [Simulate]
    void Blow()
    {
        if (blastEffect == null) return; // expect: PCS0523
        Instantiate(blastEffect).GetComponent<ParticleSystem>().Play(); // expect: PCS0510
    }

    // ...and one made on a local's line, whose test is to be a block around the lines that play it (an `if` with no
    // braces can't hold a local's line)
    public GameObject smokeEffect;

    [Simulate]
    void Smoke()
    {
        if (smokeEffect == null) return; // expect: PCS0523
        var fx = Instantiate(smokeEffect, transform.position, Quaternion.identity);
        fx.transform.SetParent(transform);
    }

    // ...one of Unity's components: the `return` is told as one on anything Unity answers, with the `if` to write
    // (and what the line then asks of Unity's is the simulation's, which can't)
    [Simulate]
    void Boom()
    {
        if (boom == null) return; // expect: PCS0542
        Instantiate(boom, transform).Play(); // expect: PCS0510
    }

    // What the simulation doesn't keep names no prefab it can make from: a static (an asset's field is the build's,
    // which it keeps: identity-assets)
    [Simulate]
    void Static() => Instantiate(shared); // expect: PCS0523

    // ...nor does an object of a class the simulation keeps none of
    [Simulate]
    void Classed() => Instantiate(choice.shieldPrefab); // expect: PCS0523

    // A component made where it's written goes first in a Spawn, and a prefab is the first too
    [Simulate]
    void Second() => Spawn(new Body(), shieldPrefab); // expect: PCS0523

    // The match's code makes the match's entities
    [Simulate]
    void Mine() => Local.Spawn(shieldPrefab); // expect: PCS0523

    // A name holds an entity or a prefab, not both: an entity given to a name that holds a prefab
    [Simulate]
    void Mixed()
    {
        foreach (var each in FindAll<Shield>()) shieldPrefab = each; // expect: PCS0523
    }

    // A field is a reference to an entity or a prefab, not both
    [Simulate]
    void Reads() => count = shieldPrefab.left; // expect: PCS0529

    [Simulate]
    void Writes() => bodyPrefab.mass = 2; // expect: PCS0529

    [Simulate]
    void Asks() => count = shieldPrefab.GetComponent<Shield>().left; // expect: PCS0529

    [Simulate]
    void Places() => transform.localPosition = shieldPrefab.transform.localPosition; // expect: PCS0529

    // An entity is made at the end of the tick, and hasn't run its OnEarlySpawned before then: what it holds can't be read
    // yet. A field set after other lines is what it is made with too
    [Simulate]
    void TooSoon()
    {
        var shield = Spawn(new Shield()).GetComponent<Shield>();
        shield.left = 5;
        count += 1;
        count += shield.left; // expect: PCS0524
        shield.left = 2; // expect: PCS0906
        shield.left += 2; // expect: PCS0524
    }

    [Simulate]
    void TooSoonMade()
    {
        var shield = Instantiate(shieldPrefab);
        shield.left = 5;
        count += 1;
        count += shield.left; // expect: PCS0524
    }

    // ...nor on the line that makes it, but for a field set there
    [Simulate]
    void AtOnce()
    {
        count += Instantiate(shieldPrefab).left; // expect: PCS0524
        count += Spawn(new Shield()).GetComponent<Shield>().left; // expect: PCS0524
        Instantiate(shieldPrefab, transform).transform.position = Vector3.zero; // expect: PCS0903
    }

    // ...and once a coroutine has waited, it is there
    [Simulate]
    void Waits() => StartCoroutine(Waited()); // expect: PCS0915

    IEnumerator Waited()
    {
        var shield = Instantiate(shieldPrefab);
        count += shield.left; // expect: PCS0524
        yield return null;
        var next = Instantiate(shieldPrefab);
        count += shield.left;
        count += next.left; // expect: PCS0524
    }

    // What a line sets, the Spawn has to make
    [Simulate]
    void NotMade()
    {
        var made = Spawn(new Shield());
        made.GetComponent<Body>().mass = 2; // expect: PCS0524
    }

    // A method of the new object's called on the lines after its Spawn is what it is made with where it only sets the
    // object's fields to what it is handed or constants (identity-made-calls): one that does more, or gives a value,
    // is refused, with what to write instead...
    [Simulate]
    void CallsMore()
    {
        var one = Instantiate(shieldPrefab);
        one.Wear(2); // expect: PCS0524
        var other = Instantiate(shieldPrefab);
        other.Take(1); // expect: PCS0524
    }

    // ...and one that would be, under a test of the maker's own that calls code, or a second such test, said so (one
    // test of what the maker knows is what it is made with on each side of it: identity-made-calls)
    [Simulate]
    void CallsUnderTest()
    {
        var two = Instantiate(shieldPrefab);
        if (Ready()) two.Arm(3); // expect: PCS0524
        var five = Instantiate(shieldPrefab);
        if (count > 3) five.Arm(3);
        if (count > 5) five.Arm(5); // expect: PCS0524
        var three = Instantiate(shieldPrefab);
        three.Arm(4);
    }

    bool Ready() => count > 3;

    static int Initial(int value) => value + 1;

    [Simulate]
    void FieldValues()
    {
        var saved = new Vector3Int(count, 0, 0);
        var good = Instantiate(shieldPrefab);
        good.left = saved.x;
        var copy = Instantiate(shieldPrefab);
        copy.capacity = count > 0 ? count : 1;
        copy.left = copy.capacity; // expect: PCS0524
        var bad = Instantiate(shieldPrefab);
        bad.left = Initial(count); // expect: PCS0906
        bad.capacity = Initial(bad.left); // expect: PCS0524
        var plank = Instantiate(bodyPrefab);
        plank.mass = Initial(count); // expect: PCS0906
        plank.velocity = count > 0 ? Vector3.up : Vector3.zero;
    }

    // ...and one with a line between it and its Spawn that is no such line, said so
    [Simulate]
    void CallsAfterAnother()
    {
        var four = Instantiate(shieldPrefab);
        count += 1;
        four.Arm(6); // expect: PCS0524
    }

    // A method taken as what an object is made with, called from plain C#, changes the simulation on this machine
    // (nothing calls it, so nothing is said of it; and at the line the engine calls it from)
    public void Rearm(Shield worn) => worn.Arm(5);
    void OnMouseDown() => Rearm(null); // expect: PCS0506

    // Unity's own object is no part of what the simulation makes
    [Simulate]
    void UnitysOwn()
    {
        var made = Spawn(new Makes()).GetComponent<Makes>();
        made.sparks = null; // expect: PCS0510
    }

    [Simulate]
    void UnitysOwnMade()
    {
        var made = Instantiate(shieldPrefab);
        made.GetComponent<Makes>().sparks = null; // expect: PCS0510
    }
}
