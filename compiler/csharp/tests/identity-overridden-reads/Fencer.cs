using System.Linq;
using PurrNet.Cheetah;

public class Fencer : Fighter
{
    public string said = "";
    Bag bag;

    public override int Power() => strength + bag.Best; // expect: PCS0938
    public override string Style => bag.blades.Count > 1 ? "two" : "one"; // expect: PCS0938
    protected override int Reach(int from) => base.Reach(from) + bag.blades.Count; // expect: PCS0938

    [On<Events.EarlySpawned>]
    void Made()
    {
        bag = GetComponent<Bag>();
        bag.blades.Add(new Blade { name = "foil", edge = 2 });
        bag.blades.Add(new Blade { name = "saber", edge = 5 });
    }

    // `sharp` is the blade in the list: a call in between leaves it where it was
    [Simulate]
    void Fence()
    {
        var sharp = bag.blades.OrderByDescending(b => b.edge).FirstOrDefault(); // expect: PCS0938
        int hit = Power() + Reach(1);
        if (sharp == null) return;
        sharp.uses++; // expect: PCS0905
        sharp.edge -= Style == "two" ? 1 : 0;
        said = $"{sharp.name} {hit} {sharp.edge} {sharp.uses} {Style}";
    }
}
