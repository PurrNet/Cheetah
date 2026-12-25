public partial class C04Derived : C04Base
{
    public int OverrideCalls;

    public override int Stride()
    {
        return base.Stride() * 3;
    }

    public override void Boost(int delta)
    {
        base.Boost(delta);
        OverrideCalls += 1;
    }
}
