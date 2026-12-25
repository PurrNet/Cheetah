// A component looked up with TryGetComponent and handed to a method that changes it, as a Unity script does: `Tick`
// soaks 2 off the shield in the test's own block and reads it through a method that only looks; `Mend` counts its try,
// then past a test that returns hands it on two calls deep, to `Add`, which mends 1. Each is changed where its test is,
// so a Wearer with no Shield soaks and mends nothing. What it saw of the shield, and how often each ran, is kept.

using PurrNet.Cheetah;

public class Wearer : SimulatedIdentity
{
    public int ticks;
    public int soaked;
    public int mended;
    public int tries;
    public int seen;

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (TryGetComponent(out Shield shield)) // expect: PCS0901
            Soak(shield, 2);
        if (TryGetComponent(out Shield read)) // expect: PCS0901
            seen = Look(read);
    }

    [Simulate]
    void Mend()
    {
        tries += 1;
        if (!TryGetComponent(out Shield worn)) // expect: PCS0901
            return;
        Repair(worn);
    }

    void Soak(Shield s, int by)
    {
        s.hp -= by;
        soaked += 1;
    }

    int Look(Shield s) => s.hp;

    void Repair(Shield s) => Add(s, 1);

    void Add(Shield s, int by)
    {
        s.hp += by;
        mended += 1;
    }
}
