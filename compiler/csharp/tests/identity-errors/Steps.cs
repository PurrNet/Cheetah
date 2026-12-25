using PurrNet.Cheetah;

// A step or a `?:` of a value that may be missing, where Purr has no such form: each says what to write. What lowers is
// in ../identity-nullable-steps.
public class Steps : SimulatedIdentity
{
    public Steps target;
    public int? pick, other;
    public int age;

    [Simulate]
    void Tick()
    {
        pick += 2; // expect: PCS0132
        pick -= other; // expect: PCS0132
        int? was = pick++; // expect: PCS0132
        target.pick++; // expect: PCS0132 PCS0906
        pick = age > 1 ? pick + 1 : 0; // expect: PCS0132
        pick = age > 1 ? 0 : other; // expect: PCS0132
        pick = age > 1 ? target?.age : 5; // expect: PCS0132
        if (was > 1) age += 1;
    }
}
