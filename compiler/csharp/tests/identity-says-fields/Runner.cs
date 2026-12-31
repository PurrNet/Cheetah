using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public class Runner : SimulatedIdentity
{
    public Clock clock;
    public Lap lap;
    public Record record;
    public Text board;

    [Simulate]
    void Run(Pad pad)
    {
        clock.seconds += Match.deltaTime;
        lap.time = clock;
        if (Match.tick == 2)
            Debug.Log($"{clock} {lap} {pad}");
        if (Match.tick == 3)
            Match.Send(new Struck { damage = 2 });
    }

    // Plain C#, which says each one's own words
    [View]
    void Show() => board.text = $"{lap} {record.best} {record.Board()} {record.Above()}";
}
