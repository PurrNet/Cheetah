using PurrNet.Cheetah;
using UnityEngine;

public class Radar : SimulatedIdentity
{
    public Enemy nearest;
    public int seen;
    public float range = 10;
    public Vector3 at;

    // A plain foreach over FindAll<T>() is a foreach over a query of T: what the loop reads of a row is the row's
    // own component, with no lookup, and a method of the row's class is handed it
    [Simulate]
    void Count()
    {
        seen = 0;
        foreach (var enemy in FindAll<Enemy>())
        {
            if (!enemy.IsDead() && Vector3.Distance(enemy.at, at) < range) seen += 1;
        }
    }

    // The row as a value is its entity: a reference to keep
    [Simulate]
    void Nearest()
    {
        float best = range;
        nearest = null;
        foreach (var enemy in FindAll<Enemy>())
        {
            float distance = Vector3.Distance(enemy.at, at);
            if (distance >= best) continue;
            best = distance;
            nearest = enemy;
        }
    }

    // `.Indexed()` says the loop must find its rows by an index, an error where it can't
    [Simulate]
    void Near()
    {
        seen = 0;
        foreach (var enemy in FindAll<Enemy>().Indexed())
        {
            if (Vector3.Distance(enemy.at, at) > range) continue;
            seen += 1;
        }
    }

    // What a row has beside its own component is asked of the World, by its entity
    [Simulate]
    void Others()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (enemy.health > 5) continue;
            if (enemy.TryGetComponent(out Body body)) at += body.velocity;
            at += enemy.transform.localPosition;
            enemy.entity.Send(new Spotted { by = this });
            if (enemy == nearest) Destroy(enemy.gameObject);
        }
    }

    // A query's rows are read: a loop that changes the rows it finds changes each through the World, in an Edit
    // that holds the test with the change. Purr puts such changes off to the end of the method, its entities on
    // threads, where they are not most of what an entity does: here they are all it does, the test among them
    // (threads.expected)
    [Simulate]
    void Burn()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (Vector3.Distance(enemy.at, at) > range) continue;
            enemy.health -= 1;
        }
    }

    // The same loop with its test asked of the tick's start: that is no read of what the loop changes, so it is
    // worked out in the row, on the entities' threads, and only the change is put off
    [Simulate]
    void Scorch()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (Vector3.Distance(enemy.Previous().at, at) > range) continue;
            enemy.health -= 1;
        }
    }

    // The same, where a method of the row's class makes the change
    [Simulate]
    void Strike()
    {
        foreach (var enemy in FindAll<Enemy>()) enemy.Hit(1);
    }

    // Read outside the change, the row is read through the World too, and the change can't be put off past it
    [Simulate]
    void Drain()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            seen += enemy.health; // expect: PCS0907
            enemy.health -= 1;
        }
    }

    // The same where the row is asked through a method of its class before it is changed: the query binds nothing,
    // every read of the row being through the World
    [Simulate]
    void Mend()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (enemy.IsDead()) continue; // expect: PCS0907
            enemy.Hit(-1);
        }
    }

    // Two loops of one method over one identity are one query; another identity's is another
    [Simulate]
    void Twice()
    {
        seen = 0;
        foreach (var enemy in FindAll<Enemy>()) seen += enemy.health;
        foreach (var enemy in FindAll<Enemy>()) seen -= 1;
        foreach (var body in FindAll<Body>()) at += body.velocity;
    }
}
