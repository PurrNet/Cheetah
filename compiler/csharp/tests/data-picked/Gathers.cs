using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// A list the elements are added to one by one, and one a search is made of
public class Gathers : SimulatedIdentity
{
    List<Foe> foes = new List<Foe> { new Foe { id = 1, hp = 4 }, new Foe { id = 2, hp = 9 }, new Foe { id = 3, hp = 2 }, new Foe { id = 4, hp = 7 } };
    public int ticks, near, far, both, again, sum;

    [Simulate]
    void Tick()
    {
        ticks++;
        var near = new List<Foe>();
        var far = new List<Foe>();
        foreach (var foe in foes)
        {
            if ((foe.hp + ticks) % 3 == 0) near.Add(foe);
            else if (foe.id != 2) far.Add(foe);
        }
        foreach (var foe in near) foe.hp += 2;
        for (int i = 0; i < far.Count; i++) far[i].hp--;
        this.near = this.near * 3 + near.Count;
        this.far = this.far * 3 + far.Count;

        List<Foe> hit = new();
        for (int i = 0; i < foes.Count; i++)
            if (foes[i].hp > 3 && hit.Count < 2) hit.Add(foes[i]);
        foreach (var foe in foes.Where(f => f.hp % 2 == 1))
            if (!hit.Contains(foe)) hit.Add(foe);
        hit.Remove(foes[0]);
        foreach (var foe in hit) foe.Hit(foe.id);
        both = both * 3 + hit.Count;

        foreach (var foe in foes) if (foe.hp < 0) foe.hp = 11 + foe.id;
        var middle = foes.GetRange(1, 2); // expect: PCS0916
        middle[1].hp++;
        again = again * 3 + middle[0].hp;
        sum = 0;
        foreach (var foe in foes) sum = sum * 5 + foe.hp + foe.hits.Count;
    }
}
