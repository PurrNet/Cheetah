using PurrNet;
using PurrNet.Cheetah;

[assembly: Settings(title = "The Drowned Archive", maxPlayers = 2)]

// Five galleries. Each seam has two staircases, always on opposite sides.
// The chart and the simulation use the same integer geometry.
public static class Archive
{
    public static int Stair(int seed, int seam, int side)
    {
        int n = seed * 31 + seam * 73 + side * 47;
        return side * 3 + (n * n / 17 + n / 3) % 2;
    }

    public static int Seal(int seed, int floor)
    {
        return floor * 5 + (seed * (floor + 2) + floor * floor) % 5;
    }

    public static bool Passage(int seed, int a, int b)
    {
        if (b < 0 || b >= 25) return false;
        if (a / 5 == b / 5) return a == b + 1 || b == a + 1;
        if (a != b + 5 && b != a + 5) return false;
        int seam = a < b ? a / 5 : b / 5;
        return a % 5 == Stair(seed, seam, 0) || a % 5 == Stair(seed, seam, 1);
    }

    public static int Chase(int seed, int at, int target)
    {
        if (at == target) return at;
        if (at / 5 == target / 5) return at < target ? at + 1 : at - 1;
        int next = at < target ? at + 5 : at - 5;
        if (Passage(seed, at, next)) return next;
        int seam = at < target ? at / 5 : at / 5 - 1;
        int side = at % 5 < 2 || (at % 5 == 2 && target % 5 < 2) ? 0 : 1;
        return at % 5 < Stair(seed, seam, side) ? at + 1 : at - 1;
    }
}

public class Depths : SimulatedIdentity
{
    public PlayerID amber, jade;
    public int first, second, seed = 7, turn, end;
    public int hunter = 24, frozen, hits, air = 44;
    public int bronze, silver, gold, flares = 2, tanks = 1;
    public int locker, cache, linked;

    [On<Events.PlayerJoined>]
    void Arrive(Events.PlayerJoined e)
    {
        if (amber == e.player || jade == e.player) return;
        if (amber == default) amber = e.player;
        else if (jade == default) jade = e.player;
    }

    [On<Events.PlayerLeft>]
    void Depart(Events.PlayerLeft e)
    {
        if (amber == e.player) amber = default;
        if (jade == e.player) jade = default;
    }

    // 0..24 moves to an adjacent room. 25 fires a flare, 26 opens a tank.
    [Command]
    public void Act(int action, [Sender] PlayerID sender = default)
    {
        if (sender == default || (sender != amber && sender != jade) || end != 0) return;
        int at = sender == amber ? first : second;
        if (action == 25)
        {
            if (flares == 0 || frozen > 0) return;
            flares--;
            frozen = 5;
        }
        else if (action == 26)
        {
            if (tanks == 0 || air > 36) return;
            tanks--;
            air += 8;
        }
        else
        {
            if (!Archive.Passage(seed, at, action)) return;
            at = action;
            if (sender == amber) first = at;
            else second = at;
            if (at == Archive.Seal(seed, 1)) bronze = 1;
            if (at == Archive.Seal(seed, 2)) silver = 1;
            if (at == Archive.Seal(seed, 3)) gold = 1;
            if (at == 4 && locker == 0)
            {
                locker = 1;
                flares += 2;
            }
            if (at == 20 && cache == 0)
            {
                cache = 1;
                tanks++;
            }
            // Both divers can prime the pump by meeting anywhere below the dock.
            if (linked == 0 && amber != default && jade != default && first == second && at >= 5)
            {
                linked = 1;
                tanks++;
                flares++;
            }
        }

        turn++;
        air--;
        // The last action makes noise. A partner can draw the hunter away.
        if (frozen > 0) frozen--;
        else
        {
            if (turn % 2 == 0) hunter = Archive.Chase(seed, hunter, at);
            if ((amber != default && first == hunter) || (jade != default && second == hunter))
            {
                hits++;
                air -= 6;
                hunter = at < 12 ? 24 : 0;
            }
        }
        if (air <= 0) end = -1;
        else if (bronze + silver + gold == 3 && at == 24) end = 1;
    }

    [Command]
    public void Dive([Sender] PlayerID sender = default)
    {
        if (sender == default || (sender != amber && sender != jade) || end == 0) return;
        seed = seed % 97 + 1;
        first = 0;
        second = 0;
        turn = 0;
        end = 0;
        hunter = 24;
        frozen = 0;
        hits = 0;
        air = 44;
        bronze = 0;
        silver = 0;
        gold = 0;
        flares = 2;
        tanks = 1;
        locker = 0;
        cache = 0;
        linked = 0;
    }
}
