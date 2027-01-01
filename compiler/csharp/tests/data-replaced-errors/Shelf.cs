using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// What a line puts something in, while what it puts there gives it another array
public class Shelf : SimulatedIdentity
{
    public int[] row = { 1, 2, 3 };
    public List<int> scores = new List<int> { 2, 3 };

    int Swap(int s)
    {
        row = new int[] { 10, 20, 30 };
        return s;
    }

    [Simulate]
    void Tick() => row[0] = scores.Sum(s => Swap(s)); // expect: PCS0536
}
