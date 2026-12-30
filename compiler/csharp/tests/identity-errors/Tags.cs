using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// What a tag and a search of Unity's scene can't say in the simulation (tests/identity-tags has what they can). A tag
// is known when the code is compiled, as a component is, and is never text: one worked out while the game runs, read
// as its name, compared with another or added to is refused with what to write. A field read as a tag is the tags it
// is given by name (tests/identity-tag-fields), so code that gives it another is refused; a search by it compiles
// (tests/identity-tag-search). A search by an object's name, by a type worked out while the game runs, or for
// something of Unity's own finds nothing the simulation keeps.
public class Tags : SimulatedIdentity
{
    const string Friendly = "Friend";

    public string enemyTag = "Enemy";
    public GameObject other;
    public int seen;
    // No method's code: nothing hands it the entities to go through
    public int others = FindObjectsOfType<Tags>().Length; // expect: PCS0521

    // What compiles and is said: a search through every one of a kind, in a method that runs for each entity each tick
    [Simulate]
    void Every()
    {
        GameObject[] all = GameObject.FindGameObjectsWithTag("Enemy"); // expect: PCS0933
        seen += all.Length;
        foreach (Tags each in FindObjectsOfType<Tags>()) seen += each.seen; // expect: PCS0933
    }

    [Simulate]
    void Asked()
    {
        // A field read as a tag is asked as it is; a local worked out here is no tag the code names
        if (other.CompareTag(enemyTag)) seen++;
        string picked = seen > 2 ? Friendly : "Boss";
        if (other.CompareTag(picked)) seen++; // expect: PCS0538
        if (other.CompareTag(Friendly)) seen++;
        if (other.tag == "") seen++; // expect: PCS0538
        if (other.tag == tag) seen++; // expect: PCS0538
    }

    [Simulate]
    void Read()
    {
        string name = other.tag; // expect: PCS0538
        switch (tag) { case "Enemy": seen++; break; } // expect: PCS0538
        seen += name.Length;
    }

    [Simulate]
    void Set()
    {
        tag += "x"; // expect: PCS0538
        other.tag = enemyTag;
        // A tag given to the field read as a tag that is no tag by name
        enemyTag += "s"; // expect: PCS0538
        // ...and text nobody can know when the code is compiled, which the words say how to pick among tags by
        enemyTag = seen.ToString(); // expect: PCS0538
        // Set inside a larger expression: its value there would be the tag's name
        if ((other.tag = "Dead") != null) seen++; // expect: PCS0538
    }

    [Simulate]
    void Searched()
    {
        if (GameObject.Find("") != null) seen++; // expect: PCS0509
        if (FindObjectOfType(typeof(Tags)) != null) seen++; // expect: PCS0509
        if (FindObjectOfType<Collider>() != null) seen++; // expect: PCS0510
        // By the tag a field holds: a query of each tag the code names, picked by the field
        foreach (GameObject found in GameObject.FindGameObjectsWithTag(enemyTag)) seen++; // expect: PCS0933
        var first = GameObject.FindWithTag(enemyTag);
        foreach (Wobble wobble in FindObjectsOfType<Wobble>()) seen++; // expect: PCS0510
        seen += FindObjectsOfType<Wobble>().Length; // expect: PCS0510
    }

    // A tag set by what a method calls is a change of the match's as one it sets itself is: none of plain C#'s, and none in
    // a query's test
    static bool Fell(Tags one) { one.tag = "Dead"; return true; }
    static bool Falls(Tags one) => Fell(one);
    [Simulate] void Felled() => Falls(other.GetComponent<Tags>());
    void Update() => Falls(other.GetComponent<Tags>()); // expect: PCS0506
    [Simulate] void Counted() => seen = FindAll<Tags>().Count(each => Falls(each)); // expect: PCS0550

    // ...and so is an event sent or an object destroyed for another, beside a tag that's only read
    struct Hurt : IEvent { }
    static bool Hurts(Tags one) { if (one.CompareTag("Dead")) return false; one.entity.Send(new Hurt()); return true; }
    static bool Ends(Tags one) { if (one.CompareTag("Dead")) return false; Destroy(one.gameObject); return true; }
    [Simulate] void Struck() { if (Hurts(other.GetComponent<Tags>())) Ends(other.GetComponent<Tags>()); }
    void LateUpdate()
    {
        Hurts(other.GetComponent<Tags>()); // expect: PCS0506
        Ends(other.GetComponent<Tags>()); // expect: PCS0506
    }
    [Simulate] void Tallied() => seen = FindAll<Tags>().Count(each => Hurts(each)); // expect: PCS0550
    [Simulate] void Cleared() => seen = FindAll<Tags>().Count(each => Ends(each)); // expect: PCS0550
}
