using PurrNet.Cheetah;

public struct Stamps : IComponent { public int Code; }

public partial class Desk : SimulatedIdentity
{
    public int Last;

    [Simulate]
    void Tick()
    {
        Last = Take();
        Clear();
    }

    public int Take()
    {
        if (!TryGetComponent(out Stamps s)) return 0; // expect: PCS0901
        int code = s.Code;
        s.Code = 0; // expect: PCS0511
        return code;
    }

    public void Clear()
    {
        if (TryGetComponent(out Stamps found)) return; // expect: PCS0901
        found.Code = 0; // expect: PCS0511
    }
}
