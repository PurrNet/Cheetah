using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

// Unity's searches of the scene, by a tag and by a class, and the tags of what they find.
public class Seeker : SimulatedIdentity
{
    const string Gone = "Dead";

    public GameObject hero;
    // Set in the Inspector alone, and asked only its tag: the entity it is of, as one the code tests is
    public GameObject marker;
    public int marked;
    public int same;
    public Transform heroAt;
    public Unit first;
    public Unit firstBy;
    public Hero any;
    public int ticks;
    public int alive;
    public int dead;
    public int health;
    public int units;
    public int heroes;
    public int firsts;
    public float far;

    // The searches that give one object: the first in the order the simulation keeps its entities
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        hero = GameObject.FindWithTag("Player");
        GameObject found = GameObject.FindGameObjectWithTag("Player");
        if (found != null) heroAt = found.transform;
        first = FindObjectOfType<Unit>();
        firstBy = FindFirstObjectByType<Unit>();
        any = FindAnyObjectByType<Hero>();
    }

    [Simulate] public void OnTick()
    {
        ticks++;
        alive = 0;
        health = 0;
        far = 0;
        // Looped over where it is asked: the loop goes through the entities that have the tag
        foreach (GameObject enemy in GameObject.FindGameObjectsWithTag("Enemy")) // expect: PCS0933
        {
            if (enemy.CompareTag(Gone)) continue;
            alive++;
            float d = Vector3.Distance(transform.position, enemy.transform.position);
            if (d > far) far = d;
        }
        // Kept: a list of them, made here
        GameObject[] gone = GameObject.FindGameObjectsWithTag(Gone); // expect: PCS0933
        dead = gone.Length;
        foreach (Unit unit in FindObjectsOfType<Unit>()) // expect: PCS0933
            health += unit.health;
        // Under an `if` with no braces: the loop and the statement are a block of their own
        if (ticks > 0) units = FindObjectsByType<Unit>(FindObjectsSortMode.None).Length; // expect: PCS0933
        heroes = Heroes();
        // The tag of what a field names: a Transform, a GameObject and an object's own class
        if (heroAt != null && heroAt.CompareTag("Player") && hero.tag == "Player") heroes += 100;
        if (first != null && first.tag != "Enemy" && !first.CompareTag(Gone)) firsts++;
        // No object, as this one is while nothing fills it: no tag is its
        if (marker.CompareTag("Enemy") || marker.tag == "Untagged") marked++;
        // The first of them all is the one the search for one gives
        Unit[] all = FindObjectsOfType<Unit>(); // expect: PCS0933
        if (all.Length == 3 && all[0] == first && all[1] != first && all[2] != first) same++;
        // A search for one ends at the first it finds: nothing is said of what it costs
        if (ticks > 100 && FindObjectOfType<Hero>() == null) ticks = 0;
        // ...and given to another object
        if (ticks == 5 && hero != null) hero.tag = "Untagged";
        if (ticks == 7 && first != null) first.gameObject.tag = "Player";
    }

    // A search in a method another one calls
    int Heroes()
    {
        int count = 0;
        foreach (Hero each in FindObjectsByType<Hero>(FindObjectsInactive.Exclude, FindObjectsSortMode.InstanceID))
            count += each.id;
        return count + GameObject.FindGameObjectsWithTag("Player").Length;
    }
}
