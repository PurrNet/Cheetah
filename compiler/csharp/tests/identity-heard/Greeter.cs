using PurrNet.Cheetah;

// A method a class overrides is heard once by each object, the override by those of its class
public class Greeter : SimulatedIdentity
{
    public int greeted;

    [On<Events.PlayerJoined>]
    protected virtual void Greet(Events.PlayerJoined joined) => greeted += 1;
}
