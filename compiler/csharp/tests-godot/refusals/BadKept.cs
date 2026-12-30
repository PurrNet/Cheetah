using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

public interface IDamageable { void Hurt(int by); }

// A query kept, an interface nobody has, and Godot's own calls, each with what to write instead
public partial class BadKept : SimulatedIdentity
{
    public List<int> Scores = new();
    public int Hits;

    [Simulate]
    void Kept()
    {
        var high = Scores.Where(s => s > 1); // expect: PCS0550
        foreach (int score in high) Hits += score;
        if (TryGetComponent(out IDamageable hurt)) hurt.Hurt(1); // expect: PCS0504
        if (Hits > 100) OS.ShellOpen("https://purrnet.dev"); // expect: PCS0548
    }
}
