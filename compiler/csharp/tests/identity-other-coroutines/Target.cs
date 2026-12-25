using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// What another object starts on this one: a coroutine, and methods that start one, at any depth of calls. Each is
// this object's, as Unity's is: it runs on this object's fields, ends with this object, and is this object's to stop.
public class Target : SimulatedIdentity
{
    public int hp = 100;
    public int age, flashes, flashed, flashedAt, bled;
    public Striker watcher;

    [Simulate] public void OnTick()
    {
        age += 1;
        // A method that starts a coroutine and returns a value, called by this object
        if (age == 10) bled = Bleed();
    }

    // Changes this object's fields before its wait (inside the call that starts it) and after
    public IEnumerator Flash()
    {
        flashes += 1;
        yield return new WaitForSeconds(0.2f);
        flashed += 1;
        flashedAt = age;
    }

    // Reads this object's fields and changes another's: started for another object it is handed its component all
    // the same, which makes it this object's
    public IEnumerator Watch()
    {
        yield return null;
        watcher.seen = hp; // expect: PCS0938
    }

    // A method that starts one, called on this object by another
    public void TakeDamage(int by)
    {
        hp -= by;
        StartCoroutine(Flash()); // expect: PCS0915
    }

    // ...and one that calls that
    public void Hit() => TakeDamage(1);

    // A method that returns a value may start one: it is a plain function
    int Bleed()
    {
        StartCoroutine(Flash()); // expect: PCS0915
        return hp;
    }
}
