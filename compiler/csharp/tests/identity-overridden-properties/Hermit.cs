using PurrNet.Cheetah;

// Needs none of what it asks whether it has: an Arm, and by way of its Claw one again. Both by a method a helper calls on it
public class Hermit : SimulatedIdentity
{
    public int hands;

    [Simulate]
    void Count()
    {
        hands = Hands.Of(this);
    }

    public int Counted()
    {
        int counted = Hands.Any(GetComponent<Arm>()) ? 10 : 3;
        if (TryGetComponent(out Claw claw)) // expect: PCS0901
            counted += claw.Armed ? 200 : 100;
        return counted;
    }
}

public static class Hands
{
    public static int Of(Hermit hermit) => hermit.Counted();

    public static bool Any(Arm arm) => arm != null;
}
