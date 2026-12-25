using PurrNet.Cheetah;

public class Tracker : Counter
{
    protected override void Tick() => base.Tick(); // expect: PCS0501
}
