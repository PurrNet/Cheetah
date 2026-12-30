using PurrNet.Cheetah;

// A property that uses what a class under it overrides, of a Mount of which only the component is at hand: which class's
// it is, the object says
public class Stable : SimulatedIdentity
{
    public Mount mount;
    public int pace;

    int PaceOf(Mount of) => of.Pace; // (handed the object itself, which has its class)

    [Simulate]
    void Time()
    {
        if (mount == null)
            return;
        pace = PaceOf(mount) + mount.Pace;
        pace += mount.Previous().Pace; // expect: PCS0528
        pace += GetComponent<Mount>().Pace; // expect: PCS0522
        if (TryGetComponent(out Mount own)) // expect: PCS0901
            pace += own.Pace; // expect: PCS0522
    }

    // (no class is under a Hinny, whose own strides those are)
    [Simulate]
    void Clock()
    {
        pace += GetComponent<Hinny>()?.Pace ?? 0; // expect: PCS0522 PCS0901
        if (TryGetComponent(out Hinny hinny)) // expect: PCS0901
            pace += hinny.Pace; // expect: PCS0522
    }

    [Simulate]
    static void Trot(Mount row) => row.load += row.Pace; // expect: PCS0522
}
