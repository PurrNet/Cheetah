using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Consensus", maxPlayers = 8)]

public struct Main : IScene { }

// Keep the course in the match. Only the small leaderboard needs a Unity view.
public struct Course : ISingleton
{
    public int[] tiles;
}

public struct Racer : IComponent
{
    public int speed, distance;
}

public static class Race
{
    [Simulate]
    static void Drive(ref Racer racer, in Course course)
    {
        int tile = course.tiles[racer.distance % course.tiles.Length];
        racer.distance += racer.speed + (tile & 3);
    }

    [On<Events.PlayerLeft>, With<Racer>]
    static void Retire(Events.PlayerLeft left, Entity self, in Owner owner)
    {
        if (owner.player == left.player) self.Destroy();
    }
}

public static class RoundView
{
    public static int finishes;
    public static int seen;
    public static int verified;
}

public partial class Round : SimulatedIdentity
{
    public int ticks;
    public int players;
    public int ready;
    public int jumps;
    public PlayerID lastDriver;
    public int racers, speeds, distance;

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin() => Match.Spawn(new Round());

    [Simulate]
    void Count()
    {
        ticks++;
        if (Input.GetKeyDown(KeyCode.Space)) jumps++;
        if (lastDriver != default)
        {
            racers = 0;
            speeds = 0;
            distance = 0;
            foreach (var racer in FindAll<Racer>())
            {
                racers++;
                speeds += racer.speed;
                distance += racer.distance;
            }
        }
        else if (ticks == 60 || ticks == 235 || ticks == 325 || ticks == 410 || ticks == 565)
        {
            View(() => RoundView.seen++);
            View(verified: true, () => RoundView.verified++);
        }
        if (ticks == 180 && ready == 4)
        {
            View(verified: true, () => RoundView.finishes++);
            Match.Finish();
        }
    }

    [Command]
    public void Ready(int points, ref Course course, [Sender] PlayerID sender = default)
    {
        // The large-room test starts a race. The shorter lifecycle tests
        // keep the same build and never allocate the track.
        if (points == -1)
        {
            course.tiles = new int[131072];
            int tile = 517;
            for (int i = 0; i < course.tiles.Length; i++)
            {
                tile ^= tile << 13;
                tile ^= tile >> 17;
                tile ^= tile << 5;
                course.tiles[i] = tile;
            }
        }
        int speed = points == -1 ? 1 : points;
        ready += speed;
        if (course.tiles.Length == 0) return;
        lastDriver = sender;
        Match.Spawn(new Racer { speed = speed }, new Owner { player = sender });
        View(() => RoundView.seen++);
        View(verified: true, () => RoundView.verified++);
    }

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined joined) => players++;

    [On<Events.PlayerLeft>]
    void Left(Events.PlayerLeft left) => players--;
}
