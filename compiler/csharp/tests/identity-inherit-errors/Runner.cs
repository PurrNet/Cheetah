using PurrNet.Cheetah;

// ...and an override of it: the mark goes on the method it overrides, which this one is the kind of
public class Runner : Walker
{
    public int strides;

    protected override void Update()
    {
        base.Update();
        strides += 2; // expect: PCS0506
    }
}
