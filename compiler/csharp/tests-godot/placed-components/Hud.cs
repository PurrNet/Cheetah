using Godot;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Duel;

// Plain C#, which Godot runs as it is
public partial class Hud : Label
{
    [Export] public DuelPlayer Target;

    public override void _Ready()
    {
        Target.Subscribe<Hit>(Flash);
        PurrEvents.Subscribe<RoundOver>(Banner, verified: true);
    }

    public override void _Process(double delta) => Text = Duel.Alive(Target) ? $"{Target.health} {Target.stats.armor}" : "down";

    void Flash(Hit hit)
    {
        if (hit.by != default) Target.Mend(hit.damage);
    }

    void Banner(RoundOver round) => Duel.Ring(round.number + 1, new Stats { armor = 5f });
}
