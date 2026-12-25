using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Gem
{
    public int id;
    public int shine;
}

// Its own methods change the objects in it, one through another
[Serializable]
public class Pouch
{
    public List<Gem> gems = new List<Gem>();
    public int polished;

    public void Polish(int by) { gems[0].shine += by; }
    public void Twice(int by) { Polish(by); Polish(by); polished++; }
    public void Drop() { gems.RemoveAt(0); }
    public void Trim() { while (gems.Count > 5) Drop(); }

    public int Shown(int by)
    {
        var first = gems[0];
        int before = first.shine;
        Twice(by);
        return first.shine * 10 + before;
    }
}

public class Boosts : SimulatedIdentity
{
    Pouch pouch = new Pouch();
    public int ticks;
    public int read;
    public int shown;
    public int kept;
    public int sum;

    // What a method of a data class changes in it, a name for one of its objects shows after, as in C#
    [Simulate]
    void Tick()
    {
        ticks++;
        pouch.gems.Add(new Gem { id = ticks % 7, shine = ticks % 4 });

        var first = pouch.gems[0];
        pouch.Polish(2);
        read = (read * 3 + first.shine) % 10007;
        pouch.Twice(1);
        read = (read * 3 + first.shine) % 10007;
        shown = (shown * 3 + pouch.Shown(ticks % 3)) % 10007;

        var last = pouch.gems[pouch.gems.Count - 1];
        int was = last.id;
        pouch.Trim();
        kept = (kept * 3 + was) % 10007;

        sum = pouch.polished;
        foreach (var gem in pouch.gems) sum = (sum * 7 + gem.id * 3 + gem.shine) % 100003;
    }
}
