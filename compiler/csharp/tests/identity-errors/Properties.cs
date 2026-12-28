using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// A property with code is the component's own where its code uses the class's own values, and one with a `get`
// alone reaches what a method does (tests/identity-getters). Each of these is neither, and is refused where the
// simulation names it, with what it reaches; plain C# reads any of them.
public class Properties : SimulatedIdentity
{
    public int hp;
    public Properties other;
    public PurrRigidbody body;
    [Local] public float shown;
    public List<int> items = new List<int>();
    int reads;

    // The one that is the component's own, for what follows
    public int Health
    {
        get => hp;
        set => hp = value < 0 ? 0 : value;
    }

    // ---- what a property with a `set` isn't handed ----

    public float Now { get => Match.time * hp; set => shown = value; }
    public Vector3 Place { get => transform.position; set => transform.position = value; }
    public Entity Me { get => entity; set => shown = 0f; }
    public int Shielded { get => GetComponent<Shield>().left; set => shown = value; }
    public bool HasOther { get => other != null; set => shown = value ? 1f : 0f; }
    public int OtherHp { get => other.hp; set => shown = value; }
    public int Worked { get => Work(); set => shown = value; }
    public int Twice { get => Worked * 2; set => shown = value; }
    public int Mine { get => Weigh(this); set => shown = value; }
    public float Raised { set => transform.position = new Vector3(0f, value, 0f); }

    // ---- what a `get` alone isn't handed either ----

    // A field that is this machine's, for code every machine runs
    public bool Seen => shown > 0;
    // What a method is refused, where the `get` has it
    public string Named => body.name; // expect: PCS0510
    // A `get` that changes something, through a method it calls
    public int Bumped => Bump();
    // More of its entity than the class's own fields, for another entity
    public Vector3 Spot => transform.position;
    // A component its `get` reads with no test: every `Properties` that is made has one
    public int Kept => GetComponent<Shield>().left;

    // ---- what a property hands on ----

    public List<int> Items => items; // (The field itself, wherever it is used: tests/identity-collection-properties)
    public IReadOnlyList<int> Either => hp > 0 ? items : new List<int>();
    public Properties Other { get => other; set => shown = 0f; } // (With a `get` alone it is as a method: tests/identity-gives)
    public PurrRigidbody Body { get => body; set => shown = 0f; }

    // ---- what a property is ----

    // (What isn't the component's own is plain C#, where a write of the simulation's state is this machine's alone)
    public int Counted { get { reads++; return hp; } } // expect: PCS0506
    // (...and one named as another class's field is, `Shield.left`, is still its own code and no field)
    public int left { get => (int)shown; set => shown = value; }
    public virtual int Open => hp;
    public int Once { get => hp; init => hp = value; } // expect: PCS0506

    int Work() => hp;

    int Bump()
    {
        hp += 1;
        return hp;
    }

    static int Weigh(Properties of) => 1;

    [Simulate]
    void Use()
    {
        Health += 1;
        hp += (int)Now; // expect: PCS0517
        hp += (int)Place.x; // expect: PCS0517
        if (Me == entity) hp += 1; // expect: PCS0517
        hp += Shielded; // expect: PCS0517
        if (HasOther) hp += 1; // expect: PCS0517
        hp += OtherHp; // expect: PCS0517
        hp += Worked; // expect: PCS0517
        hp += Twice; // expect: PCS0517
        hp += Mine; // expect: PCS0517
        Raised = 2f; // expect: PCS0517
        if (Seen) hp += 1; // expect: PCS0517
        if (Named == "x") hp += 1;
        hp += Bumped; // expect: PCS0517
        if (other != null) hp += (int)other.Spot.x; // expect: PCS0902
        hp += Kept;
        hp += Items.Count;
        hp += Either.Count; // expect: PCS0517
        foreach (var i in Either.Where(i => i > 0)) hp += i; // expect: PCS0517
        var held = Other; // expect: PCS0517
        var unity = Body; // expect: PCS0517
        hp += Counted; // expect: PCS0517
        hp += Open;
        hp += Once; // expect: PCS0517
    }

    // A [View] is plain C#, where the property is C#'s own
    [View]
    void Show()
    {
        if (other != null) shown = other.Twice;
    }

    // A component is made from its fields: a property's code runs once the entity is there
    [On<Hit>]
    void Makes(Hit hit)
    {
        Spawn(new Properties { Health = 3 }); // expect: PCS0517 PCS0505
        // ...so one set on the line after a Spawn is no part of the Spawn, as a field's would be
        var made = Spawn(new Properties()).GetComponent<Properties>(); // expect: PCS0505
        made.Health = 3; // expect: PCS0524
        // ...nor one set on the line that makes the entity
        Spawn(new Properties()).GetComponent<Properties>().Health = 3; // expect: PCS0524
    }

    // (One first named in a function named as a value, which the simulation once found late, is found with the
    // code that names the function)

    // Plain C# sets a property that is the component's own as it sets a field: on this machine alone
    void OnGUI()
    {
        Health = 2; // expect: PCS0506
        left = 2;
        shown = Health + Twice + Items.Count;
    }
}
