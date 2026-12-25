// Prefabs, run: compiler/tests/e2e/identity_prefabs_run_test.c ticks the Purr
// this lowers to, with objects.tprefab beside it for what Unity's bake writes of the prefabs, and holds every number
// the Probe counts. Wolf is an Enemy of health 20 at the origin, Bear one of health 80 at x = 1, Box a Crate of
// weight 5; the Nest, at x = 4, has this Spawner with its fields set as the Inspector would set them, and the Probe.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Spawner : SimulatedIdentity
{
    public Enemy enemyPrefab;       // Wolf
    public GameObject cratePrefab;  // Box, as any prefab
    public GameObject shotPrefab;   // Box again, every object made from which is asked for its Crate
    public List<Enemy> waves;       // Wolf, Bear
    public Wave wave;               // Two of Bear
    public Enemy none;              // A prefab's field the Inspector left empty
    public Enemy last;              // An entity: handed to no Instantiate
    public int ticks, skipped;

    [Simulate]
    void Run()
    {
        ticks++;
        // The prefab as it is
        if (ticks == 1) Instantiate(enemyPrefab);
        // Put somewhere, with values set over the prefab's, and kept
        if (ticks == 2)
        {
            var enemy = Instantiate(enemyPrefab, new Vector3(1, 2, 3), Quaternion.identity);
            enemy.health = 50;
            enemy.rank = 2;
            enemy.leader = last;
            last = enemy;
        }
        // Under a parent, where the prefab's own place is the place under it
        if (ticks == 3)
        {
            var child = Instantiate(enemyPrefab, transform);
            child.rank = 3;
            child.leader = last;
        }
        // From a list, and from a struct's field through a method that takes a prefab
        if (ticks == 4)
        {
            foreach (var each in waves) Instantiate(each);
            for (int i = 0; i < wave.count; i++) Make(wave.what, 40 + i);
        }
        // A GameObject's prefab, and one whose object is asked for its class
        if (ticks == 5)
        {
            Instantiate(cratePrefab, new Vector3(9, 0, 0), Quaternion.identity);
            var shot = Instantiate(shotPrefab);
            shot.GetComponent<Crate>().weight = 7;
        }
        // No prefab is null
        if (ticks == 6)
        {
            if (none != null) Instantiate(none);
            else skipped++;
        }
        // What was made is destroyed as any entity is, and a reference to it then names nothing
        if (ticks == 7 && last != null) Destroy(last.gameObject);
        // Made and set in one line: the value is what it is made with
        if (ticks == 8)
        {
            Instantiate(shotPrefab).GetComponent<Crate>().weight = 9;
            Instantiate(enemyPrefab).rank = 9;
        }
        // What was made goes after a time, in the match's time: a tenth of a second is three ticks, two tenths six
        if (ticks == 9)
        {
            var crate = Instantiate(cratePrefab);
            Destroy(crate, 0.1f);
            var enemy = Instantiate(enemyPrefab);
            enemy.rank = 100;
            enemy.tier = 7;
            Destroy(enemy.gameObject, 0.2f);
        }
    }

    void Make(Enemy what, int rank)
    {
        var enemy = Instantiate(what);
        enemy.rank = rank;
    }
}
