public class Sword : Weapon
{
    public int edge = 2;

    public override int Cost => edge * 10;
    public override int Hit(int level) => damage + edge * level;
    public override string Label => "sword " + base.Label;
}
