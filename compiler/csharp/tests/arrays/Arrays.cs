// The game of ../identity-arrays-note written by hand with lists in static methods: its twin, whose schedule must
// be this one's. What is an array there is a list here, as a person writes it: a new array is the list cleared and
// made that long, and what changes a struct's text or calls its method takes the struct out of its list and puts it
// back. Each system has the name the identity's method lowers to, so the two schedules are compared as they are.

using System.Collections.Generic;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Arrays", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Round
{
    public int count;
    [Default(1f)] public float rate;
}

public struct Mark
{
    public int hits;
    public string label;

    public void Hit() => hits++;
}

public struct Post : IComponent
{
    public int id;
}

public struct Spawner : IComponent
{
    public List<Round> rounds;
    public List<Entity> waypoints;
    [Default(new[] { 10, 20, 30 })] public List<int> costs;
    [Length(4)] public int[] lanes;
    public List<int> sent;
    public int index;
    public int gold;
    public float3 at;
}

public struct Board : IComponent
{
    public List<Mark> marks;
    public List<int> scores;
    public List<int> best;
    public int total;
}

public static class Arrays
{
    [Simulate]
    static void Board_Update(ref Board board)
    {
        var first = board.marks[0];
        first.Hit();
        board.marks[0] = first;
        var second = board.marks[1];
        second.hits += 2;
        board.marks[1] = second;
        var third = board.marks[2];
        third.label = "last";
        board.marks[2] = third;
        if (board.scores.Count < board.marks.Count)
        {
            int length = board.marks.Count;
            board.scores.Clear();
            board.scores.Resize(length);
        }
        Add(ref board.scores, board.marks[0].hits);
        board.best.Resize(2);
        board.best[0] = math.max(board.best[0], Total(board.scores));
        var weights = new[] { 3, 2, 1 };
        board.total = Total(board.scores) * weights[0];
        var top = new List<int>(board.scores);
        top[0] = 0;
        board.total += Total(top) + Blank(2).Count;
    }

    [On<Events.EarlySpawned>]
    static void Spawner_Awake(Events.EarlySpawned spawned, ref Spawner spawner)
    {
        int length = spawner.rounds.Count;
        spawner.sent.Clear();
        spawner.sent.Resize(length);
    }

    [Simulate]
    static void Spawner_Update(ref Spawner spawner, World world)
    {
        if (spawner.index >= spawner.rounds.Count) return;
        Round round = spawner.rounds[spawner.index];
        spawner.sent[spawner.index] += round.count;
        foreach (int cost in spawner.costs)
            spawner.gold += cost;
        if (spawner.waypoints.Count > 0)
            spawner.at = world.LocalToWorld(spawner.waypoints[spawner.index % spawner.waypoints.Count]).c3.xyz; // expect: PCS0938
        spawner.lanes[spawner.index % spawner.lanes.Length]++;
        spawner.index++;
    }

    static void Add(ref List<int> values, int by)
    {
        for (int i = 0; i < values.Count; i++)
            values[i] += by;
    }

    static int Total(List<int> values)
    {
        int sum = 0;
        foreach (int value in values)
            sum += value;
        return sum;
    }

    static List<int> Blank(int count)
    {
        var made = new List<int>();
        made.Resize(count);
        return made;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var post = Spawn(new Post { id = 1 }, new Transform { localPosition = new float3(1, 0, 0) });
        Spawn(new Spawner
        {
            rounds = new List<Round> { new Round { count = 2 }, new Round { count = 4, rate = 2f } },
            waypoints = new List<Entity> { post },
        });
        Spawn(new Board
        {
            marks = new List<Mark> { new Mark(), new Mark(), new Mark() },
            scores = new List<int> { 1, 2 },
            best = new List<int> { 0 },
        });
    }
}
