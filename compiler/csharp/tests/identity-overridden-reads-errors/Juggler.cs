public class Juggler : Thrower
{
    public override int Power()
    {
        bag.blades.RemoveAt(0); // expect: PCS0905
        return strength + 1;
    }
}
