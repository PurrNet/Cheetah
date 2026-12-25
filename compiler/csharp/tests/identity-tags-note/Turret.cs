using System.Collections;
using Transform = UnityEngine.Transform;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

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
