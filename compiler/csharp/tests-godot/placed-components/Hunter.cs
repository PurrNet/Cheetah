// The components of a project's .purr files on nodes, as simulated C# has them: a class of purr's for each (DuelPlayer.cs), named
// as a simulated class of the game's own. What they hold is read and changed through the World, and a function of a .purr
// file takes a node as a method of the game's does
using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Authoring;
using PurrNet.Cheetah.Game.Duel;

public partial class Hunter : SimulatedComponent
{
    [Export] public DuelPlayer Target;
    [Export] public Boss Enemy;
    public List<DuelPlayer> Others = new();
    public int Left;
    public float Armor;
    public Team Side;

    [Simulate]
    void Tick()
    {
        if (Target == null) return;
        Target.health -= 1; // expect: PCS0905
        Target.stats.armor = Target.stats.armor * 2f;
        Target.points["hits"] = 3;
        Armor = Target.stats.armor + Target.Previous().stats.armor;
        Side = Target.team;
        if (Duel.Alive(Target)) Left++;
        Duel.Harden(Target, 1.5f);
        Duel.Heal(Target, 2, Team.Red);
        foreach (var other in FindAll<DuelPlayer>())
        {
            if (other == Target) continue;
            other.health++; // expect: PCS0905
            Duel.Harden(other, 1f);
            Others.Add(other);
        }
        foreach (var other in Others)
            if (other != null) other.stats.inner.small++; // expect: PCS0905
        Hurt(Target, 3);
        AddComponent(new DuelShield { left = 4f });
        if (Others.Count > 0 && Others[0] != null) Armor += Duel.Between(Target, Others[0], new Stats { armor = 1f });
    }

    // Its own entity's, whose result can be used where it's called
    [Simulate]
    void Own()
    {
        if (!TryGetComponent(out DuelPlayer own)) return;
        Left += Duel.Heal(own, 1, Team.Blue);
        own.target = Target.Entity;
    }

    // One of a class under the component's own: what the .purr file has of it, and what the class adds
    [Simulate]
    void Fight()
    {
        if (Enemy == null) return;
        Enemy.Rage++;
        Enemy.health--; // expect: PCS0905
        Duel.Harden(Enemy, 2f);
        if (Duel.Alive(Enemy)) Left--;
        foreach (var boss in FindAll<Boss>())
            if (Duel.Alive(boss)) Duel.Heal(boss, boss.Rage, Team.Red); // expect: PCS0905
        if (Left == 100) Spawn(new Boss { health = 3 }, new Hunter(), new Spin { speed = 2f });
    }

    [Simulate]
    void Say()
    {
        if (Target == null || Left != 7) return;
        Target.Send(new Hit { damage = 3, by = Entity, worn = Target.stats });
        Match.Send(new RoundOver { number = Left, scores = new List<int> { 1, 2 } });
        Target.Mend(3);
        Duel.Ring(Left, new Stats { armor = 2f });
    }

    // Each entity that has both
    [Simulate]
    static void Rest(DuelPlayer p, Spin s) { if (s.speed > 0f) p.seen.Clear(); }

    [View]
    void Show()
    {
        if (Target != null && Duel.Alive(Target)) GD.Print(Target.health, " ", Target.stats.armor);
    }

    static void Hurt(DuelPlayer p, int by) { p.health -= by; Duel.Harden(p, by); }
}
