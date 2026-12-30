using PurrNet.Cheetah;

// Hands another object's Unit, a class with classes under it, to Drill.Train: which body runs, and the components of
// the classes above it, are the object's, which a function handed the component doesn't hold
public class Sergeant : SimulatedIdentity
{
    public Unit squad;

    [Simulate]
    void Order()
    {
        if (squad != null)
            Drill.Train(ref squad);
    }

    // The component an Edit's block has names no entity
    [Simulate]
    void Punish(ref World world)
    {
        world.Edit(squad.entity, (ref Unit unit) => unit.Push()); // expect: PCS0522
    }
}

public static class Drill
{
    public static void Train(ref Unit unit) => unit.Hurt(1); // expect: PCS0522
}
