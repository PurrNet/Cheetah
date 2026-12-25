using PurrNet.Cheetah;

public class Spire : Tower
{
    public int height;

    public override void Upgrade() => height++; // expect: PCS0501

    protected override void Reset() => height = 0;
}
