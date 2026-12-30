public class BigPup : Pup
{
    public int extra = 10;

    public override int Weight => base.Weight + extra + base.size;
}
