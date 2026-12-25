public class Twice : Tally
{
    protected override void Counts()
    {
        base.Counts();
        total += 1000;
        base.Counts();
    }
}
