using System.Linq;
using PurrNet.Cheetah;

// Changes it too, in a loop, in a kept list and of the one a query finds
public class Healer : SimulatedIdentity
{
    public int healed, before;
    [Simulate]
    void Heal()
    {
        foreach (var orc in Match.FindAll<Orc>())
        {
            before += orc.hp; // expect: PCS0907
            if (orc.Dead) { orc.hp += 5; orc.rage++; healed++; }
            else if (orc.Worth > 12) orc.hp -= 1;
        }
        var weak = Match.FindAll<Orc>().Where(o => o.Previous().hp < 9).OrderByDescending(o => o.hp).ToList(); // expect: PCS0902 PCS0916
        foreach (var orc in weak) orc.hp += 1;
        if (Match.FindAll<Elf>().FirstOrDefault(e => !e.Dead) is Elf elf) elf.hp += weak.Count; // expect: PCS0902
        int n = 0;
        foreach (var orc in Match.FindAll<Orc>().OrderBy(o => o.hp)) orc.rage += n++; // expect: PCS0902 PCS0916
    }
}
