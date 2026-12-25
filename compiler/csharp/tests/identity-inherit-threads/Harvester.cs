public class Harvester : Unit
{
    public int carried;

    protected override void Rest() => carried--;
}
