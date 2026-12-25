using PurrNet.Cheetah;

public struct Poke : IEvent { public int strength; }
public struct Spark : IComponent { public float heat; }

// Another simulated class, which the Lamp's views reach through a reference
public class Target : SimulatedIdentity
{
    public int hp;
    [Local] public int shown;
}
