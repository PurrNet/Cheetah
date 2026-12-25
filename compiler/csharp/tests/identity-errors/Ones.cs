using PurrNet.Cheetah;

// `Instance = this;` in `Awake` is run for the simulation too, by a method written for it, where nothing but the
// class's own messages of Unity's set the static. Here a [Simulate] method sets it as well: the static is then the
// simulation's code's to set, like any other it keeps, and `Awake`, plain C#, can't.
public class Ones : SimulatedIdentity
{
    public static Ones Instance;

    public int life = 3;

    void Awake()
    {
        Instance = this; // expect: PCS0506
    }

    [Simulate]
    void Tick()
    {
        life--;
        if (life == 0) Instance = null; // expect: PCS0931
    }
}
