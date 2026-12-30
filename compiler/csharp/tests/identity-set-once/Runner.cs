using System.Collections.Generic;
using PurrNet.Cheetah;

// `??=` works out once, from the left, where its value goes, then asks and sets that one place. A place that a call finds is found
// on a line before, and what comes after `??=` is worked out only where there is none
public class Runner : SimulatedIdentity
{
    public Lane lane, spare;
    public Runner rival;
    public List<Lane> lanes = new List<Lane>();
    public int turn;

    int Next() => turn++ % 4;
    Lane Nearest() { turn++; return lane; }
    Runner Pick() { turn++; return rival; }

    [Simulate]
    void Found()
    {
        lanes[Next()] ??= spare;
        lanes[Next()] ??= Nearest();
        Nearest().first ??= rival; // expect: PCS0902 PCS0938
        Nearest().next.first ??= Pick(); // expect: PCS0902 PCS0938
        lanes[Next()].first ??= Pick(); // expect: PCS0902 PCS0938
        Nearest().best ??= Next();
        if (turn > 3) lanes[turn++] ??= spare;
    }

    // Nothing here does anything as it's found, so nothing is kept
    [Simulate]
    void Plain()
    {
        lane ??= spare;
        lanes[turn] ??= spare;
        lane.first ??= Pick(); // expect: PCS0902 PCS0938
    }

    // What a call after `?.` gives is asked and read as one
    [Simulate]
    void Asked()
    {
        rival = rival?.Pick() ?? this; // expect: PCS0902 PCS0906
        if (rival?.Pick() != null) turn = 0; // expect: PCS0902
        if (rival?.Pick() is null) turn = 1; // expect: PCS0902
        lane = Nearest()?.next ?? spare;
    }
}
