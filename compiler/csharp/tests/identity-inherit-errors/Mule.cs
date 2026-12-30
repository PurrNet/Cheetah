using PurrNet.Cheetah;

public class Mule : Mount
{
    int asked;

    public override int Weight => load * 2;
    public override int Counted { get { asked++; return load; } }
    public override int Shown => shown;
    public override int Kept { get => load + 1; set => load = value; }
    public override int Pace => Legs * 2 + load;
}
