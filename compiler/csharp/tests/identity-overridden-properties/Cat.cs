public class Cat : Beast
{
    public int lives = 9;

    public override int Weight => lives;
    public override int Legs => size + 2;
    protected override int Walk() => Legs + lives;
    public override int MaxHp { get; } = 40;
}
