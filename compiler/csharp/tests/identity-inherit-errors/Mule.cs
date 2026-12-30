using PurrNet.Cheetah;

public class Mule : Mount
{
    int asked;

    public override int Weight => load * 2;
    public override int Counted { get { asked++; return load; } }
    public override int Shown => shown;
    public override int Kept { get => load + 1; set => load = value; }

    // One command for every Mule: a Hinny has other strides
    [Command, WithOwnership]
    public void Hasten() => load = base.Pace; // expect: PCS0522
}
