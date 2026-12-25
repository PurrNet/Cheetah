using PurrNet.Cheetah;

// `Current = this;` with no test, in `Start`: each one made takes the place, as in Unity the last to start has it
public class Lead : SimulatedIdentity
{
    public static Lead Current { get; private set; }

    public int mark;

    void Start() => Current = this;
}
