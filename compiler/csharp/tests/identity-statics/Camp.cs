using PurrNet.Cheetah;

// `if (Home == null) Home = this;`: the first made keeps the place, and the others live on beside it
public class Camp : SimulatedIdentity
{
    public static Camp Home;
    public static int Fires;

    public int mark;
    public int seen;

    void OnEnable()
    {
        if (Home == null) Home = this;
    }

    // Reads a static itself and calls a method that changes it: it is handed the singleton `mut`, for the method it
    // calls, and each camp finds what the one before it left
    [Simulate]
    void Warm()
    {
        seen = Fires;
        if (mark == 7) Light();
    }

    void Light() => Fires++; // expect: PCS0931
}
