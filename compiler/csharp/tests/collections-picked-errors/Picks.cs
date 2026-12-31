// What a line picks or a method hands back is a copy while values are copied: a change of it is refused, and so is a loop over
// it whose own lines change what it goes over. Each once, with what to write instead (says.expected). The answers of what's
// taken are same_answers' (tests/same_answers/cases/csharp/picked.txt).

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public struct Cell
{
    public int x;
    public void Grow(int by) { x += by; }
}

public class Picks : SimulatedIdentity
{
    int[] mine = { 1, 2, 3 };
    int[] more = { 4, 5, 6 };
    int[] none;
    List<int> few = new List<int>();
    List<int> many = new List<int>();
    List<int> nobody;
    Cell[] cells = new Cell[2];
    Cell[] others = new Cell[2];
    Dictionary<int, int> by = new Dictionary<int, int>();
    public Picks next;
    public bool first;
    public int sum;

    int[] Mine() => mine;
    Dictionary<int, int> By() => by;
    int[] Which(bool one) { if (one) return mine; return more; }
    void Set() { mine[2] = 40; }

    [On<Events.Spawned>]
    void Changed()
    {
        (first ? mine : more)[2] = 50; // expect: PCS0403
        (first ? few : many).Add(1); // expect: PCS0403
        bool gone = (first ? few : many).Remove(5); // expect: PCS0403
        if ((first ? few : many).Remove(6)) sum++; // expect: PCS0403
        (first ? cells : others)[1].Grow(5); // expect: PCS0403
        Mine()[2]++; // expect: PCS0403
        sum += gone ? 1 : 0;
    }

    [On<Events.Spawned>]
    void Looped()
    {
        foreach (int x in first ? mine : more) { sum += x; mine[2] = 50; } // expect: PCS0403
        foreach (int x in Mine()) { sum += x; Set(); } // expect: PCS0403
        foreach (int x in Which(first).Where(v => v > 1)) { sum += x; more[2] = 60; } // expect: PCS0403
        foreach (var pair in By()) { sum += pair.Value; by[2] = 60; } // expect: PCS0403
        // Taken: another array's change, another object's, one the loop ends at, and a copy C# too makes first
        foreach (int x in first ? mine : mine) { sum += x; more[2] = 60; }
        foreach (int x in next.Mine()) { sum += x; mine[0] = x; }
        foreach (int x in Mine()) if (x == 2) { mine[2] = 50; break; }
        foreach (int x in Mine().ToList()) { sum += x; mine[2] = 50; }
    }

    [On<Events.Spawned>]
    void Nothing()
    {
        sum += (none ?? mine).Length; // expect: PCS0103
        sum += (nobody ?? few).Count; // expect: PCS0103
    }
}
