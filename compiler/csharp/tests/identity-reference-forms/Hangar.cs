using PurrNet.Cheetah;
using UnityEngine;

// AddComponent of an identity whose code reaches `transform` (Glider), from code that says nothing of its entity's
// Transform: an entity that has none is given one with the Glider, and one that has it keeps its values.
public class Hangar : SimulatedIdentity
{
    public Glider wing;     // Every entity with a Glider has a Transform
    public Enemy guard;     // An Enemy's code reaches no `transform`: its entity may have none
    public int ready;

    // if (world.Has<Transform>(this)) this.Add(Glider); else this.Add(Glider, Transform);
    [On<Events.EarlySpawned>]
    void Launch(Events.EarlySpawned spawned)
    {
        AddComponent<Glider>();
    }

    // The values go with either; under an `if` with its own `else`, the two stay one statement
    [Simulate]
    void Refit()
    {
        if (ready > 3) AddComponent(new Glider { lift = 2 });
        else ready += 1;
    }

    // On a reference: a Glider's entity has its Transform, an Enemy's is asked
    [Simulate]
    void Lend()
    {
        if (ready == 2) wing.AddComponent(new Glider { lift = 3 }); // expect: PCS0938
        if (ready == 3) guard.AddComponent<Glider>(); // expect: PCS0938
    }
}
