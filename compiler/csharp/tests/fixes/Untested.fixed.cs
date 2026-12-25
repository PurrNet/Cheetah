using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

// A reference used with no test that it names an entity (PCS0938): the fix writes the test the hint names on the line
// before the first such use, in its block, which covers the uses after it there. None where leaving needs a value, in
// an expression-bodied method, or under an `if` that holds the line alone.
public class Untested : SimulatedIdentity
{
    public Transform target;
    public List<Transform> all = new List<Transform>();
    public int hp;
    public Vector3 read, total;

    [Simulate]
    void Reads()
    {
        hp += 1;
        // what it reads
        if (target == null) return;
        read = target.position;
        read += target.position;
    }

    [Simulate]
    void Sums()
    {
        foreach (var each in all)
        {
            if (each == null) continue;
            total += each.position;
        }
    }

    IEnumerator Drain()
    {
        yield return null;
        if (target == null) yield break;
        read = target.position;
    }

    [Simulate]
    void Starts()
    {
        if (hp > 100) StartCoroutine(Drain());
    }

    [Simulate]
    void Gated()
    {
        if (hp > 5) read = target.position;
    }

    [Simulate]
    void Bare() => read = target.position;

    Vector3 Peek()
    {
        return target.position;
    }

    [Simulate]
    void Peeks() => read = Peek();
}
