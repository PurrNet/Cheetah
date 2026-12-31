// Collections that would hold null, which none of the simulation's can

using System.Collections.Generic;
using PurrNet.Cheetah;

public class Gaps : SimulatedIdentity
{
    public List<int?> maybe = new List<int?>(); // expect: PCS0300
    public float?[] parts = new float?[4]; // expect: PCS0300
    public int?[,] board = new int?[3, 3]; // expect: PCS0300
    public Dictionary<int, bool?> asked = new Dictionary<int, bool?>(); // expect: PCS0300
    public Queue<int?> next = new Queue<int?>(); // expect: PCS0300

    [Simulate]
    void Run()
    {
        var row = new List<float?>(); // expect: PCS0300
        row.Add(null);
        maybe.Add(null);
        if (board[1, 0] == null)
            board[1, 0] = 4;
    }
}
