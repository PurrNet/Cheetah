using System.Collections.Generic;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What a body can read, each in a method of its own: all of them are asked, and one yes is enough
public class Guard : SimulatedIdentity
{
    public PlayerID target;
    public Hero prey;
    public Hero[] others;
    public List<Hero> heroes = new List<Hero>();
    public Dictionary<PlayerID, int> hate = new Dictionary<PlayerID, int>();
    public float range = 5;
    public Vector3 home;
    public int? grudge;

    [ShouldPredict]
    bool SeesMine(PlayerID player)
    {
        var mine = heroes.FirstOrDefault(h => h.who == player); // expect: PCS0938
        return mine != null && Vector3.Distance(mine.transform.position, transform.position) < range;
    }

    [ShouldPredict] bool HatesMe(PlayerID player) => hate.TryGetValue(player, out int much) && much > 3;

    [ShouldPredict] bool HuntsMe(PlayerID player) => prey != null && prey is Hero hero && hero.who == player;

    [ShouldPredict] bool AnyOfMine(PlayerID player) => heroes.Any(h => h.who == player && h.team > 0) || others.Length > 3; // expect: PCS0938

    [ShouldPredict] bool MineIsFar(PlayerID player) => owner == player ? range > 3 : home.sqrMagnitude > 4;

    [ShouldPredict]
    bool ByRange(PlayerID player)
    {
        return range switch { < 1 => false, > 10 => true, _ => target == player };
    }

    [ShouldPredict]
    bool NearestIsMine(PlayerID player)
    {
        float best = float.MaxValue;
        Hero nearest = null;
        foreach (var hero in Match.FindAll<Hero>())
        {
            float d = (hero.transform.position - transform.position).sqrMagnitude;
            if (d < best) { best = d; nearest = hero; }
        }
        return nearest != null && nearest.who == player;
    }

    [ShouldPredict] bool Healthy(PlayerID player) => TryGetComponent(out Health health) && health.Alive && target == player;

    [ShouldPredict] bool Strong(PlayerID player) => GetComponent<Health>().hp > 3 && target == player;

    // A line in the log changes nothing
    [ShouldPredict]
    bool Watched(PlayerID player)
    {
        if (home.y > 50) Debug.Log($"asked at {transform.position}");
        if (range < 0) Debug.LogWarning("a range below nothing");
        return target == player;
    }

    [ShouldPredict] bool Late(PlayerID player) => Match.time > 3 && Match.tick > 90 && grudge.HasValue && grudge.Value > 1 && Hero.rounds < 3;

    [ShouldPredict]
    bool FirstIsMine(PlayerID player)
    {
        var sorted = heroes.Where(h => h.team == 1).OrderBy(h => h.transform.position.x).ToList(); // expect: PCS0916 PCS0938
        return sorted.Count > 0 && sorted[0].who == player; // expect: PCS0938
    }

    [ShouldPredict]
    bool OnTeamTwo(PlayerID player)
    {
        bool mine() => target == player;
        return mine() || TeamOf(player) == 2;
    }

    [ShouldPredict] bool LastIsMine(PlayerID player) => Last(heroes) is { } last && last.who == player;

    static T Last<T>(List<T> of) where T : class => of.Count > 0 ? of[of.Count - 1] : default;

    int TeamOf(PlayerID of)
    {
        for (int i = 0; i < heroes.Count; i++)
            if (heroes[i].who == of) return heroes[i].team; // expect: PCS0938
        return -1;
    }
}
