using PurrNet.Cheetah;

// Each tick, loops that change the units through the array; the spare is outside every range and keeps its hp
public class Squad : SimulatedIdentity
{
    public Unit[] units;
    public Unit spare;
    public int n, ticks;

    [Simulate]
    void Drill()
    {
        ticks++;
        int k = 1;
        // The `for`'s own variable, the body one statement
        if (ticks == 1)
            for (int i = 0; i < units.Length; i++)
                units[i].hp = 0; // expect: PCS0938
        // ...braced, and under an `if` that reads it
        if (ticks == 2)
        {
            for (int i = 0; i < units.Length; i++)
            {
                if (i > 1)
                    units[i].hp = 2;
            }
        }
        // ...a local of the loop's block
        if (ticks == 3)
        {
            for (int i = 0; i < 2; i++)
            {
                int at = i + 1;
                units[at].hp = 3; // expect: PCS0938
            }
        }
        // A counter the incrementors move on, another unit each turn: a field, and a local declared before the `if`
        if (ticks == 4)
        {
            n = 0;
            for (int i = 0; i < 3; i++, n++)
                units[n].hp = 4; // expect: PCS0938
        }
        if (ticks == 4)
            for (int i = 0; i < 3; i++, k++)
                units[k].hp = 40; // expect: PCS0938
        // ...one the body moves on, and one the entity's own index moves on
        if (ticks == 5)
        {
            n = 1;
            for (int i = 0; i < 2; i++)
            {
                units[n].hp = 5;
                n++;
            }
            n = 2;
            for (int i = 0; i < 2; i++)
                units[n++].hp = 6; // expect: PCS0938
        }
        // A unit nothing of the loop names: one Edit around the loop
        if (ticks == 6)
            for (int i = 0; i < 3; i++)
                units[0].hp += 1; // expect: PCS0938
        // A `while` whose test reads the counter, which the body moves on
        if (ticks == 7)
        {
            n = 0;
            while (n < units.Length)
                units[n++].hp = 7;
        }
        // A local of a `switch`'s section
        switch (ticks)
        {
            case 8:
                int last = units.Length - 1;
                units[last].hp = 8; // expect: PCS0938
                break;
        }
    }
}
