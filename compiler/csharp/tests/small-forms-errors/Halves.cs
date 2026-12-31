using System.Collections.Generic;
using PurrNet.Cheetah;

// A method in two parts: the one that's called has no body, so it would do nothing
public partial class Halves : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public Half half;
    int n;

    [Simulate]
    void Calls()
    {
        Add(1);
        scores.ForEach(Take);
        half.Fold(2);
        Never(3);
    }

    // What runs by itself has its body, and one with none anywhere does nothing in C# either
    [Simulate]
    partial void Whole();
    partial void Whole() => n += 1;
    partial void Never(int by);

    private partial void Add(int by); // expect: PCS0200
    private partial void Add(int by) => n += by;
    private partial void Take(int score); // expect: PCS0200
    private partial void Take(int score) => n -= score;
}

public partial struct Half
{
    public int size;

    public partial void Fold(int times); // expect: PCS0200
    public partial void Fold(int times) => size /= times;
}
