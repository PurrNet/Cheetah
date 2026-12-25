# Arrays set in the Inspector

The comment above a method is the Purr it lowers to: its system's or handler's parameters, the name aside, and
after a colon what purrc says of its threads; a comment at a line's end is what that line becomes. Each class is
a file under `using PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`; what they name
and don't show is the test's `Support.cs`.

```csharp
using System;
using Transform = UnityEngine.Transform;

[Serializable]
public class Round
{
    public int count;
    public float rate = 1f;
}

public class Spawner : SimulatedIdentity
{
    public Round[] rounds;                        // List<Round> rounds;
    public Transform[] waypoints;                 // List<Entity> waypoints;
    public int[] costs = { 10, 20, 30 };          // List<int> costs = [10, 20, 30];
    [Length(4)] public int[] lanes;               // int[4] lanes;   its length said: a fixed array
    int[] sent;                                   // List<int> sent;
    public int index;
    public int gold;
    public Vector3 at;

    // event(EarlySpawned) (mut Spawner spawner)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        sent = new int[rounds.Length];            // the list emptied and made that long, each element zero
    }

    // system (mut Spawner spawner, World world): across threads
    [Simulate]
    public void OnTick()
    {
        if (index >= rounds.Length) return;       // spawner.rounds.count
        Round round = rounds[index];
        sent[index] += round.count;               // spawner.sent[spawner.index] += round.count;
        foreach (int cost in costs)               // foreach (int cost in spawner.costs)
            gold += cost;
        if (waypoints.Length > 0)
            at = waypoints[index % waypoints.Length].position; // expect: PCS0938
        lanes[index % lanes.Length]++;
        index++;
    }
}
```

```csharp
using System;

public struct Mark
{
    public int hits;
    public string label;

    public void Hit() => hits++;                  // mut void Hit()
}

public class Board : SimulatedIdentity
{
    public Mark[] marks = new Mark[3];            // List<Mark> marks = [default, default, default];
    public int[] scores;
    public int[] best;
    public int total;

    // system (mut Board board): across threads
    [Simulate]
    public void OnTick()
    {
        marks[0].Hit();                           // the array's own element: taken out, Hit, put back
        marks[1].hits += 2;                       // board.marks[1].hits += 2;   a number is changed where it is
        marks[2].label = "last";                  // text: taken out and put back
        if (scores.Length < marks.Length)
            scores = new int[marks.Length];       // the list emptied and made that long
        Add(ref scores, marks[0].hits);           // Add(board.scores, board.marks[0].hits);
        Array.Resize(ref best, 2);                // board.best.Resize(2);
        best[0] = Mathf.Max(best[0], Total(scores));
        int[] weights = { 3, 2, 1 };              // int[3] weights = [3, 2, 1];   only read by index: a fixed array
        total = Total(scores) * weights[0];
        int[] top = (int[])scores.Clone();        // mut List<int> top = board.scores;   a copy
        top[0] = 0;
        total += Total(top) + Blank(2).Length;
    }

    static void Add(ref int[] values, int by)     // void Add(mut List<int> values, int by)
    {
        for (int i = 0; i < values.Length; i++)
            values[i] += by;
    }

    static int Total(int[] values)                // int Total(List<int> values)
    {
        int sum = 0;
        foreach (int value in values)
            sum += value;
        return sum;
    }

    static int[] Blank(int count) => new int[count];
}
```
