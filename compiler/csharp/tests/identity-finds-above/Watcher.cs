using System.Linq;
using PurrNet.Cheetah;

// Reads what Body, above Orc, has of the Orcs it finds
public class Watcher : SimulatedIdentity
{
    public int sum, alive, weakest, best, twice, most;
    [Simulate]
    void Look()
    {
        sum = 0;
        foreach (var orc in Match.FindAll<Orc>()) sum += orc.hp + orc.rage;
        alive = Match.FindAll<Orc>().Count(o => !o.Dead);
        weakest = Match.FindAll<Orc>().Where(o => o.hp > 1).OrderBy(o => o.hp).ThenBy(o => o.rage).First().rage; // expect: PCS0938
        best = Match.FindAll<Orc>().Where(o => !o.Dead).Sum(o => o.Worth);
        twice = Match.FindAll<Orc>().Sum(o => o.Twice());
        Orc top = null;
        foreach (var orc in Match.FindAll<Orc>()) if (top == null || orc.hp > top.hp) top = orc;
        most = top?.hp ?? -1;
    }
}
