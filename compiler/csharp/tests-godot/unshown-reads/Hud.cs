using Godot;

public partial class Hud : Label
{
    [Export] public Hero Hero;

    public override void _Process(double delta)
    {
        Text = $"{Hero.Bag.Gold}";
        Text += Hero?.Bags.Count;
        if (Hero.Banks.TryGetValue(1, out var bank))
            Text += bank.Gold;
        Text += Hero.Pile.Count; // expect: PCS0601
        Text += Hero.Pile.Count; // said once a field
        Text += Hero.Map[1, 2]; // expect: PCS0601
        Text += Hero.Pack.Count; // a number of a struct arrives, whatever is beside it
        Text += Hero.Pack.Next.Count; // expect: PCS0601
        Text += Hero.Coins + Hero.Rich();
        Text += Hero.Waits; // expect: PCS0601
        Text += Hero.Waiting(); // expect: PCS0601
        Text += Hero.Scores.Count + Hero.Rows[0].Length + Hero.Spent;
        Feel(Hero);
    }

    void Feel(Hero hero)
    {
        if (hero.Mood is Angry) // expect: PCS0601
            Text += hero.Kind;
    }
}
