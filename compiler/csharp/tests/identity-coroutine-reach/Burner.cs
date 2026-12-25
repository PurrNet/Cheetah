// Coroutines that reach another entity between their waits, as Unity's do everywhere: through a reference's field, a
// method of the other's, a test a wait is made by. Each is an async function handed the World beside its own
// component, so what it reaches is asked for again each time it goes on. What one reaches before its first `yield`
// runs inside the method that starts it, and is that method's reach; what it reaches after is its task's.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Burner : SimulatedIdentity
{
    public Foe target, doomed;
    public int age, burned, seen, scorchedAt, watchedAt, kept, keptAt, goneAt, lastSeen;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(Burn(3)); // expect: PCS0915
            StartCoroutine(Watch()); // expect: PCS0915
            StartCoroutine(Outlive()); // expect: PCS0915
        }
        if (age == 2) Kindle();
        if (age == 3) Share();
    }

    // Another entity's field changed after each wait, and its method called after the last
    IEnumerator Burn(int times)
    {
        for (int i = 0; i < times; i++)
        {
            yield return new WaitForSeconds(0.2f);
            target.hp -= 2; // expect: PCS0938
            burned += 1;
        }
        yield return null;
        target.TakeDamage(1);
    }

    // Changed before the first wait, inside the method that starts it, and read after
    IEnumerator Scorch()
    {
        target.hp -= 10; // expect: PCS0938
        scorchedAt = age;
        yield return null;
        seen = target.hp;
    }

    // A method that starts a coroutine and reaches another entity: lowered to a plain function, which starts the task
    void Kindle()
    {
        if (target.hp > 0) StartCoroutine(Scorch()); // expect: PCS0915 PCS0938
    }

    // A wait made by a test of another entity's field
    IEnumerator Watch()
    {
        yield return new WaitUntil(() => target.hp < 88); // expect: PCS0938
        watchedAt = age;
    }

    // What is read of the other entity where the coroutine starts is a value the coroutine keeps
    void Share()
    {
        int left = target.hp; // expect: PCS0938
        StartCoroutine(Keep(left)); // expect: PCS0915
    }

    IEnumerator Keep(int was)
    {
        yield return new WaitForSeconds(0.3f);
        kept = was;
        keptAt = age;
    }

    // A reference kept across waits names its entity or nothing: the other is destroyed while this waits
    IEnumerator Outlive()
    {
        while (doomed != null)
        {
            lastSeen = doomed.age;
            yield return null;
        }
        goneAt = age;
    }
}
