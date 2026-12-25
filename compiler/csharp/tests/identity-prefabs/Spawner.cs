// Prefabs: a field set in the Inspector to a prefab asset, and what `Instantiate` makes from it. A name holds a
// prefab by what the lines ask of it: handed to `Instantiate` (or `Spawn`), or given to and from a name that is.
// Every form once; identity-prefabs-run runs them.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

public class Spawner : SimulatedIdentity
{
    public Enemy enemyPrefab;               // A simulated class's: a prefab whose root has an Enemy
    public GameObject bulletPrefab;         // A GameObject's, every object made from which is asked for its Bullet
    public GameObject cratePrefab;          // A GameObject's, asked nothing: any prefab
    public Transform markerPrefab;          // A Transform's is the same
    [SerializeField] Enemy bossPrefab;      // Private and serialized
    [Length(2)] public Enemy[] waves;
    public List<GameObject> drops = new List<GameObject>();
    public Wave wave;
    public Dictionary<int, Enemy> byRank = new Dictionary<int, Enemy>();    // Filled by the code
    public GameObject maybePrefab;          // A GameObject's whose made object plain C# asks for a Body with a test: any prefab
    public GameObject sparksPrefab;         // Handed to Instantiate by plain C# alone (Preview.cs): Unity's own, no prefab here
    public Enemy last;                      // Handed to no Instantiate: an entity
    public Transform muzzle;                // An entity too
    public int made;

    // Every form of Instantiate. A position is the root's place in the world; a parent is set when the tick ends,
    // the place kept as Unity keeps it (the prefab's own under the parent, or the one given in the world)
    [Simulate]
    void Forms()
    {
        if (enemyPrefab == null) return;
        Instantiate(enemyPrefab);
        Instantiate(enemyPrefab, transform.position, transform.rotation);
        Instantiate(enemyPrefab, transform);
        Instantiate(enemyPrefab, transform, true);
        Instantiate(enemyPrefab, new Vector3(1, 2, 3), Quaternion.identity, muzzle);
        Instantiate<Enemy>(bossPrefab);
        Object.Instantiate(cratePrefab, Vector3.zero, Quaternion.identity);
        Instantiate(markerPrefab);
        Spawn(enemyPrefab);
        made += 1;
    }

    // The object kept, and what the lines right after set of it: the values it is made with, over the prefab's
    [Simulate]
    void Kept()
    {
        var enemy = Instantiate(enemyPrefab, new Vector3(1, 2, 3), Quaternion.identity);
        enemy.health = 50;
        enemy.leader = last;
        enemy.GetComponent<Body>().velocity = Vector3.up;
        enemy.transform.localScale = Vector3.one * 2;
        last = enemy;
    }

    // A GameObject's prefab, the object asked for its class: kept as the GameObject, as the class, cast, `as`
    [Simulate]
    void Shoot()
    {
        var shot = Instantiate(bulletPrefab, muzzle.position, muzzle.rotation); // expect: PCS0938
        var bullet = shot.GetComponent<Bullet>();
        bullet.speed = 9;
        bullet.owner = this;
    }

    [Simulate]
    void ShootDirect()
    {
        var bullet = Instantiate(bulletPrefab).GetComponent<Bullet>();
        bullet.damage = 2;
    }

    [Simulate]
    void ShootAs()
    {
        var shot = Instantiate(bulletPrefab) as GameObject;
        shot.GetComponent<Bullet>().damage = 3;
    }

    [Simulate]
    void ShootCast()
    {
        GameObject shot = (GameObject)Instantiate(bulletPrefab, transform);
        shot.GetComponent<Bullet>().damage = 4;
        shot.transform.localPosition = Vector3.forward;
    }

    // The object's place set after it is made, as Unity's own code often has it
    [Simulate]
    void Placed()
    {
        var crate = Instantiate(cratePrefab);
        crate.transform.position = transform.position + Vector3.up;
        crate.transform.rotation = Quaternion.identity;
    }

    // The new entity kept in a field: an assignment is the same as a declaration
    [Simulate]
    void Remembered()
    {
        last = Instantiate(enemyPrefab);
        last.health = 7;
    }

    // Lists, arrays and a struct's field of prefabs; a prefab as a local, an argument and a result
    [Simulate]
    void Many()
    {
        foreach (var each in waves)
            if (each != null) Instantiate(each);
        if (drops.Count > 0) Instantiate(drops[made % drops.Count], transform.position, Quaternion.identity);
        for (int i = 0; i < wave.count; i++) Instantiate(wave.what);
        var pick = made % 2 == 0 ? enemyPrefab : bossPrefab;
        Make(pick, 3);
        Make(Strongest(), 1);
    }

    Enemy Strongest() => bossPrefab != null ? bossPrefab : enemyPrefab;

    void Make(Enemy what, int health)
    {
        var enemy = Instantiate(what);
        enemy.health = health;
    }

    // A map of prefabs, a prefab asked whether there is one, two compared and one given to another, and a
    // GameObject's prefab as a local and an argument
    [Simulate]
    void Picks()
    {
        byRank[made] = enemyPrefab;
        if (byRank.TryGetValue(made - 1, out var ranked)) Instantiate(ranked);
        if (cratePrefab) Instantiate(cratePrefab);
        if (bossPrefab != enemyPrefab) bossPrefab = enemyPrefab;
        var crate = cratePrefab;
        if (made > 2 && drops.Count > 0) crate = drops[0];
        Drop(crate);
        // Made and set in one line: the value is what it is made with
        Instantiate(maybePrefab).GetComponent<Body>().velocity = Vector3.up;
        Instantiate(enemyPrefab).health = 3;
        Instantiate(cratePrefab).transform.position = new Vector3(0, made, 0);
    }

    void Drop(GameObject what) => Instantiate(what, Vector3.zero, Quaternion.identity);

    // The value handed on where the new entity is used: the parent is set by a helper that gives the entity back
    [Simulate]
    void Under()
    {
        last = Instantiate(enemyPrefab, transform);
        if (made > 3) Destroy(Instantiate(enemyPrefab, muzzle).gameObject);
    }

    // What was made is destroyed as any entity is
    [Simulate]
    void Ends()
    {
        if (made == 5 && last != null) Destroy(last.gameObject);
    }

    // What was made goes after a time, in the match's time, whether it is kept by its class or as its GameObject.
    // And reads of a reference around the lines that make an entity: one read for the lines before them, a read
    // where it stands in the values the entity is made with, and one again for the lines after
    [Simulate]
    void Timed()
    {
        if (last == null) return;
        int health = last.health;
        float speed = last.speed;
        var enemy = Instantiate(enemyPrefab);
        enemy.health = health + last.health;
        enemy.speed = speed;
        made += last.health;
        made += (int)last.speed;
        Destroy(enemy.gameObject, 2f);
        GameObject crate = Instantiate(cratePrefab, transform.position, Quaternion.identity);
        Destroy(crate, 0.5f);
        Destroy(Instantiate(markerPrefab).gameObject, made);
    }

    // A prefab a player picks is a command's parameter
    [Command]
    void Build(Enemy what, Vector3 where, [Sender] PlayerID sender = default)
    {
        if (what == null) return;
        Instantiate(what, where, Quaternion.identity);
        made += 1;
    }

    // This machine's own entity, from the simulation's local code: a static view (a class's own [View] is plain C#)
    [View, Native]
    static void Mine(Spawner spawner)
    {
        if (spawner.made == 2) Local.Spawn(spawner.enemyPrefab);
    }

    // A Spawn of components is no Instantiate: what the line after it sets is told to no Awake (Enemy.cs reads it)
    [Simulate]
    void Marks()
    {
        if (made != 5) return;
        var fresh = Spawn(new Enemy()).GetComponent<Enemy>();
        fresh.marked = made;
    }
}
