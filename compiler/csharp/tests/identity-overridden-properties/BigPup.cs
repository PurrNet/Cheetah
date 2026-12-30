public class BigPup : Pup
{
    public int extra = 10;

    public override int Weight => base.Weight + extra + base.size;
    public override int Rank => base.Rank * 2;
}
