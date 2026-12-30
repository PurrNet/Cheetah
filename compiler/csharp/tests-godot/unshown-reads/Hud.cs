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
        Text += Hero.Pile.Count;
        Text += Hero.Map[1, 2];
        Text += Hero.Pack.Count; // a struct arrives, whatever is beside the method it holds
        Text += Hero.Pack.Next.Count;
        Text += Hero.Pack.Opened != null; // expect: PCS0601
        Text += Hero.Pack.Opened == null; // said once a field
        Text += Hero.Coins + Hero.Rich();
        Text += Hero.Waits + Hero.Waiting();
        Text += Hero.Opens; // expect: PCS0601
        Text += Hero.Scores.Count + Hero.Rows[0].Length + Hero.Spent;
        Feel(Hero);
    }

    void Feel(Hero hero)
    {
        if (hero.Mood is Angry angry)
            Text += angry.Heat;
        if (hero.Mood is Angry { Vent: null })
            Text += hero.Kind;
    }
}
