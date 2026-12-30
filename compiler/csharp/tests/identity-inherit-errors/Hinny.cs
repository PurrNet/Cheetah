using PurrNet.Cheetah;

public class Hinny : Mule
{
    protected override int Strides() => 5;

    public Hinny rival;
    int outpaced;

    // Of another Hinny, handed by `ref`: its Mount isn't at hand
    void Outpace(ref Hinny other) => outpaced = other.Pace; // expect: PCS0522

    [Simulate]
    void Race()
    {
        if (rival != null) // expect: PCS0902
            Outpace(ref rival); // expect: PCS0906
    }
}
