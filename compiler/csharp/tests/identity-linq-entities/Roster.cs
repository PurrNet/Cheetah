// LINQ over entities: what a Select of
// FindAll<T>()'s rows names, each once (Distinct); a list of references and a list of objects, each with a missing one,
// through OfType (which passes over it) and Cast (which keeps it); a lambda handed the objects OfType gives, which is
// handed the entity; each object's component, the line a refusal of OfType<Unit>() over objects says to write; and
// groups of references. compiler/tests/e2e/identity_linq_entities_test.c ticks the Purr this lowers to and checks each
// field against what C# gives, worked out by hand.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public class Roster : SimulatedIdentity
{
    public List<Unit> units = new List<Unit>();
    public List<GameObject> objects = new List<GameObject>();
    public int ticks;
    // What FindAll<Unit>()'s rows name, each once
    public int owners, ownersSet, made;
    // A missing one passed over, and kept
    public int present, listed, presentObjects, listedObjects, on, components;
    public Unit lastPresent, firstListed;
    // Groups of references
    public int groups, pairTeam, groupOrder;
    public Unit mostOwned;

    // Copies with one more, of a list and of a dictionary of them
    public int copied, keyed;
    public Unit lastCopied;

    // The objects of the units it keeps, a missing one where the list has one
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        foreach (var unit in units)
            objects.Add(unit != null ? unit.gameObject : null);
    }

    [Simulate]
    void Count()
    {
        ticks += 1;
        // In the second tick the third object is turned off, which FindAll<Unit>() then passes over
        if (ticks == 2)
            objects[2].SetActive(false); // expect: PCS0938
        owners = FindAll<Unit>().Select(u => u.owner).Distinct().Count();
        ownersSet = FindAll<Unit>().Select(u => u.owner).Where(o => o != null).Distinct().Count();
        made = FindAll<Unit>().Select(u => u.gameObject).Distinct().Count();
        present = units.OfType<Unit>().Count();
        listed = units.Cast<Unit>().Count();
        lastPresent = units.OfType<Unit>().Last();
        firstListed = units.Cast<Unit>().First();
        presentObjects = objects.OfType<GameObject>().Count();
        listedObjects = objects.Cast<GameObject>().Count();
        on = objects.OfType<GameObject>().Count(o => o.activeSelf);
        components = objects.Select(o => o != null ? o.GetComponent<Unit>() : null).Where(x => x != null).Count();
        // Groups in the order their first row comes, each row in the list's order
        groups = units.OfType<Unit>().GroupBy(u => u.owner).Count();
        pairTeam = units.OfType<Unit>().GroupBy(u => u.team).Where(g => g.Count() == 2).Select(g => g.Key).FirstOrDefault();
        groupOrder = 0;
        foreach (var g in units.OfType<Unit>().GroupBy(u => u.team))
            groupOrder = groupOrder * 10 + g.Key * 3 + g.Count();
        mostOwned = units.OfType<Unit>().Where(u => u.owner != null).GroupBy(u => u.owner).MaxBy(g => g.Count()).Key;
        var more = new List<Unit>(units) { units[2] };
        copied = more.Count;
        lastCopied = more[more.Count - 1];
        var first = new Dictionary<int, Unit> { [1] = units[0] };
        keyed = new Dictionary<int, Unit>(first) { [2] = lastCopied }.Count;
    }
}
