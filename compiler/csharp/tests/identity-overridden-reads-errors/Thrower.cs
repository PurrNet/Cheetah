using System.Linq;
using PurrNet.Cheetah;

public class Thrower : Fighter
{
    public string said = "";
    protected Bag bag;

    public override int Power() => strength;

    [Simulate]
    void Throw()
    {
        var sharp = bag.blades.OrderByDescending(b => b.edge).FirstOrDefault();
        if (sharp == null) return;
        int hit = Power();
        said = $"{sharp.name} {hit}"; // expect: PCS0536
    }
}
