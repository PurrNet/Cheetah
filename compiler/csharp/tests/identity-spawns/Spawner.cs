// Spawning the Unity way: an entity is made, and the lines right after set its values. An entity is made at the end
// of the tick, so there is none to change on the next line: what those lines set is what the entity is made with.
// A field handed to Instantiate holds a prefab wherever the line is, in plain C# too (identity-prefabs has what a
// prefab is made into): the component keeps which one, set in the Inspector.

using PurrNet.Cheetah;
using UnityEngine;

public class Spawner : SimulatedIdentity
{
    public Enemy last;                  // Dereferenced nowhere, passed to no Spawn: an entity
    public Enemy enemyPrefab;           // Passed to Instantiate, by plain C# here: a prefab
    public int made;
    public Vector3 at;

    // The new entity, named by one of its identities: what is set of it, of its other components and of its
    // transform is set in the Spawn. The name is the entity from then on
    [Simulate]
    void Make()
    {
        var enemy = Spawn(new Enemy(), new Body()).GetComponent<Enemy>();
        enemy.health = 50;
        enemy.GetComponent<Body>().velocity = at;
        enemy.transform.localPosition = at;
        last = enemy;
        made += 1;
    }

    // Named as the Entity the Spawn gives. What a line sets takes the place of what the braces set
    [Simulate]
    void MakePlain()
    {
        var made = Spawn(new Enemy { health = 5, leader = last }, new Body());
        made.GetComponent<Enemy>().health = 7;
        made.GetComponent<Body>().velocity = at * 2;
    }

    // A value that calls the game's code stays where it is worked out: the line is no part of the Spawn, and what
    // it would change isn't there yet (identity-spawn-errors), so it is set in the braces
    [Simulate]
    void MakeCounted()
    {
        Spawn(new Enemy { health = Next() }, new Body());
    }

    int Next() => made * 2;

    // Made and set in one line, with no name between: the value goes in the braces
    [Simulate]
    void MakeAtOnce()
    {
        Spawn(new Enemy(), new Body()).GetComponent<Enemy>().health = 3;
        Spawn(new Enemy { health = 4 }, new Body()).GetComponent<Body>().velocity = at;
    }

    // Unity's side: plain C#, which makes the field a prefab's
    void OnMouseDown()
    {
        Instantiate(enemyPrefab); // expect: PCS0948
    }
}
