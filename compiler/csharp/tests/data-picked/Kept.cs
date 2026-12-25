using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// Lists of copies still: nothing changes a foe while one is used, and a list whose elements are made here
public class Kept : SimulatedIdentity
{
    List<Foe> foes = new List<Foe> { new Foe { id = 1, hp = 4 }, new Foe { id = 2, hp = 9 }, new Foe { id = 3, hp = 2 } };
    public int ticks, read, made;

    [Simulate]
    void Tick()
    {
        ticks++;
        var best = foes.OrderByDescending(f => f.hp).Take(2).ToList(); // expect: PCS0916
        foreach (var foe in best) read = read * 3 + foe.id;
        foes[ticks % 3].hp += 5;

        var fresh = new List<Foe>();
        for (int i = 0; i < 2; i++) fresh.Add(new Foe { id = i, hp = foes[i].hp * 2 });
        fresh[0].hp++;
        made = made * 3 + fresh[0].hp + foes[0].hp;
    }
}
