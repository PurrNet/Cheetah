# Tags and scene searches

The comment above a method is the Purr it lowers to: its system's or handler's parameters, the name aside, and
after a colon what purrc says of its threads; a comment at a line's end is what that line becomes. Each class is
a file under `using PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`; what they name
and don't show is the test's `Support.cs`.

```csharp
public class Enemy : SimulatedIdentity
{
    public int health = 3;
    public int bossTicks;

    // system (mut Enemy enemy, World world): across threads
    [Simulate]
    public void OnTick()
    {
        if (CompareTag("Boss")) bossTicks++;              // world.Has<UnityEngine.Tags.Boss>(this)
        if (health > 0) health--;
        else if (tag != "Dead") gameObject.tag = "Dead";  // !world.Has<UnityEngine.Tags.Dead>(this), UnityEngine.SetTag.Dead(this);
    }
}
```

```csharp
using System.Collections;
using Transform = UnityEngine.Transform;

public class Turret : SimulatedIdentity
{
    public Transform player;
    public Enemy weakest;
    public int near;
    public int wave;
    public float range = 5f;

    // async event(Spawned) (mut Turret turret, query (with UnityEngine.Tags.Player) everyTaggedPlayer, query (with UnityEngine.Tags.Enemy) everyTaggedEnemy)
    [On<Events.Spawned>]
    IEnumerator OnSpawned()
    {
        GameObject found = GameObject.FindWithTag("Player");    // the first entity that has the tag, or none
        if (found != null) player = found.transform;
        // A coroutine searches too: each time it goes on, what has the tag then
        while (true)
        {
            wave++;
            yield return new WaitForSeconds(1f);
            while (GameObject.FindWithTag("Enemy") != null)
                yield return null;
        }
    }

    // system (Transform transform, mut Turret turret, query (Enemy enemy) everyEnemy, query (with UnityEngine.Tags.Enemy) everyTaggedEnemy, World world): across threads
    [Simulate]
    public void OnTick()
    {
        near = 0;
        foreach (GameObject enemy in GameObject.FindGameObjectsWithTag("Enemy"))   // a loop over the query: no list is made // expect: PCS0933
            if (Vector3.Distance(transform.position, enemy.transform.position) < range) near++;
        weakest = null;
        foreach (Enemy enemy in FindObjectsOfType<Enemy>())      // foreach (var enemy in everyEnemy) // expect: PCS0933
            if (weakest == null || enemy.health < weakest.health) weakest = enemy;
    }
}

public static class Score
{
    // system (mut Totals totals, query (with UnityEngine.Tags.Enemy) everyTaggedEnemy, query (with Turret) everyTurret, query (with Enemy) everyEnemy, World world): once
    [Simulate]
    static void Count(ref Totals totals)
    {
        totals.enemies = GameObject.FindGameObjectsWithTag("Enemy").Length;   // counted: no list is made
        totals.turrets = Object.FindObjectsOfType<Turret>().Length;
        Enemy any = Object.FindObjectOfType<Enemy>();
        totals.anyHealth = any != null ? any.health : 0;
    }
}
```
