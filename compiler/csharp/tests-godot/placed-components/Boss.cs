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
        if (Rage == 9) Mend(more: 1, by: 4);
    }

    // The .purr file's events, and its commands, which the match can queue as a player's machine sends them
    [On<Hit>]
    void OnHit(Hit hit) => Rage += hit.damage;

    [On<RoundOver>]
    void OnOver(RoundOver round)
    {
        foreach (var other in FindAll<DuelPlayer>()) other.Mend(round.number);
    }
}
