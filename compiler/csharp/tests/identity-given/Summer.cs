using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Overloads that each loop over what they find and call a method of what they found: what they take is in one order, and
// each call is for its own loop's
public class Summer : SimulatedIdentity
{
    public int all, places;
    public int from = 1;

    [Simulate]
    void Sums()
    {
        all = Sum(2) + Sum(2f) + Sum(true);
    }

    int Sum(int by)
    {
        int found = 0;
        foreach (var one in FindAll<Unit>()) found += one.Worth() * by;
        return found;
    }

    int Sum(float by)
    {
        int found = from;
        places += (int)transform.position.x;
        foreach (var siren in FindAll<Siren>()) places += siren.Rings();
        foreach (var one in FindAll<Unit>()) found += one.Worth() * (int)by;
        return found;
    }

    int Sum(bool asks)
    {
        int found = 0;
        foreach (var one in FindAll<Unit>()) found += asks ? one.Worth() : 1;
        return found;
    }
}
