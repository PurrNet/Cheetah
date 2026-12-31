public class Orc : Body
{
    public int rage;
    public override int Worth => hp + rage;
}
