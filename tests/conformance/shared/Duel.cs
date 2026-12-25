using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Combat;
using PurrNet.Cheetah.Game.Combat.Rules;

[assembly: Settings(title = "duel", tickRate = 60)]
public struct Main : IScene { }

public partial class Duel : SimulatedIdentity
{
    public Stats stats;
    public Stance stance;
    public int turn;
    public Mark mark;
    public int reach;
    public int latest;

    [Simulate]
    void Tick()
    {
        turn += 1;
        stance = Stance.Strike;
        if (turn % 4 == 0) stance = Stance.Guard;
        stats = Combat.Advance(stats, stance, turn);
        latest = stats.hits.Count * 100 + stats.hits[stats.hits.Count - 1];
        if (turn == 1) mark = Rules.Start();
        mark = Rules.Place(mark, Rules.Cell(turn), turn);
        reach = Rules.Reach(mark);
        if (mark.zone == Zone.Far && reach >= 10000) reach = -1;
    }
}
