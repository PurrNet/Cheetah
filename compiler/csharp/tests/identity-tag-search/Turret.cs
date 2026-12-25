using PurrNet.Cheetah;
using UnityEngine;

// A search by the tag a field holds, as the tower defence tutorial's turret writes it: the Inspector says which tag
// each turret aims at. The field is kept as which of the game's tags it holds, a number, and each search goes through
// a query of each tag the game's code names, picked by the field.
public class Turret : SimulatedIdentity
{
    public string enemyTag = "Enemy";
    public float range = 6f;
    public Transform target;
    public Creep targetCreep;
    public float shortest;
    public int inRange;
    public int count;
    public GameObject first;
    public int letters;
    public int bossTicks;
    public int ticks;

    [Simulate] public void OnTick()
    {
        ticks++;
        GameObject[] enemies = GameObject.FindGameObjectsWithTag(enemyTag); // expect: PCS0933
        float shortestDistance = Mathf.Infinity;
        GameObject nearestEnemy = null;
        foreach (GameObject enemy in enemies)
        {
            float distanceToEnemy = Vector3.Distance(transform.position, enemy.transform.position);
            if (distanceToEnemy < shortestDistance)
            {
                shortestDistance = distanceToEnemy;
                nearestEnemy = enemy;
            }
        }

        if (nearestEnemy != null && shortestDistance <= range)
        {
            target = nearestEnemy.transform;
            targetCreep = nearestEnemy.GetComponent<Creep>();
            shortest = shortestDistance;
        }
        else
        {
            target = null;
            targetCreep = null;
        }

        // Looped over where it is written, counted, and the first of them
        inRange = 0;
        foreach (GameObject enemy in GameObject.FindGameObjectsWithTag(enemyTag)) // expect: PCS0933
            if (Vector3.Distance(transform.position, enemy.transform.position) <= range) inRange++;
        count = GameObject.FindGameObjectsWithTag(enemyTag).Length; // expect: PCS0933
        first = GameObject.FindWithTag(enemyTag);

        // Read as text, compared with a tag by name, and given one by name
        letters = enemyTag.Length;
        if (enemyTag == "Boss") bossTicks++;
        if (ticks == 4) enemyTag = enemyTag == "Enemy" ? "Boss" : "Enemy";
    }
}
