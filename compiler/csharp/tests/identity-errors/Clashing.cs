using PurrNet.Cheetah;

// A class's constant is `Class_Name` in Purr (../identity-constants, ../static-classes), which another class's may be
// too where one class is named as the other and the start of its constant: the one name twice is refused
public class Clashing : SimulatedIdentity
{
    const int Most_Seen = 3;
    public int seen;

    [Simulate]
    void Count() => seen = Most_Seen + Clashing_Most.Seen;
}

public static class Clashing_Most
{
    public const int Seen = 4; // expect: PCS0019
}
