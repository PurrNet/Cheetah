// A method run later by its name (`Invoke(nameof(Ring), 0.1f)`) is called from a handler made for it, which is handed
// what the method is handed: the singleton of a static it uses, and, for a method that reads where its entity is in
// the world, the World that says what is above the entity (a handler takes no matrix of its own); and the query of a
// list of another class's instances its loop goes through (`Node.Nodes`).

using PurrNet.Cheetah;
using UnityEngine;

public class Alarm : SimulatedIdentity
{
    public static int Rung;

    public int age, rangAt, facedAt, bothAt, heard, stock;
    public Vector3 ahead;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            Invoke(nameof(Ring), 0.1f);
            Invoke(nameof(Face), 0.1f);
            Invoke(nameof(Both), 0.2f);
            Invoke(nameof(Stock), 0.1f);
        }
    }

    void Stock()
    {
        foreach (var node in Node.Nodes) stock += node.amount;
    }

    void Ring()
    {
        Rung += 1;
        rangAt = age;
    }

    void Face()
    {
        ahead = transform.forward;
        facedAt = age;
    }

    void Both()
    {
        Rung += 10;
        heard = Rung;
        ahead += transform.forward;
        bothAt = age;
    }
}
