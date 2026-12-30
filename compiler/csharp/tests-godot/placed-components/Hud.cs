using Godot;
using PurrNet.Cheetah.Game.Duel;

// Plain C#, which Godot runs as it is
public partial class Hud : Label
{
    [Export] public DuelPlayer Target;

    public override void _Process(double delta) => Text = Duel.Alive(Target) ? $"{Target.health} {Target.stats.armor}" : "down";
}
