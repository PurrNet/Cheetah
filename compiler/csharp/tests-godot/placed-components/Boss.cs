using Godot;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Duel;

// A .purr component and more
[GlobalClass]
public partial class Boss : DuelPlayer
{
    [Export] public int Rage = 3;

    [Simulate]
    void Tick()
    {
        if (health < 50) Rage++;
        Duel.Harden(this, 1f);
        stats.inner.small = Rage;
    }
}
