// A class that makes entities from prefabs, as a Unity developer writes it: what its fields are is read from what its
// lines do with them. The files beside it (Assets/Enemies/Wolf.prefab, Pack.prefab, Nest.prefab, Yard.unity) are
// written by hand, as Unity writes a reference to a prefab: the object's ID in the prefab's file, the prefab's GUID.
// compiler/cli/tests/unity_csharp_test.cmake lowers this, bakes the files and compiles the two together.
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Spawner : SimulatedIdentity
{
    public Enemy enemyPrefab;       // Handed to Instantiate: a prefab whose root has an Enemy
    public GameObject packPrefab;   // ...and any prefab, by its GameObject
    public List<Enemy> waves;       // ...and a list of them
    public Enemy first;             // Read as an entity: an object of the scene
    public int made;

    [Simulate]
    void Make()
    {
        if (made >= 3) return;
        var enemy = Instantiate(enemyPrefab, new Vector3(made, 0, 0), Quaternion.identity);
        enemy.hp = 50;
        enemy.leader = first;
        Instantiate(packPrefab);
        foreach (var wave in waves) Instantiate(wave);
        made += 1;
    }
}
