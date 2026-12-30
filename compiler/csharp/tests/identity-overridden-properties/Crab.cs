using PurrNet.Cheetah;

// With a Claw it needs the Arm its grip reads, and alone it needs none. Which it has isn't known of a prefab, whose Crab always
// asks for an Arm (identities.expected)
public class Crab : SimulatedIdentity
{
    public int held;

    [Simulate]
    void Pinch()
    {
        held = 1;
        if (TryGetComponent(out Claw claw)) // expect: PCS0901
            held = claw.Grip;
    }
}
