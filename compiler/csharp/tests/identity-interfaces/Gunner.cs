using System.Collections.Generic;
using PurrNet.Cheetah;

// A Unit that reaches the others through interfaces: `target` is the Crate, `other` the Harvester, `tool` the Lever,
// and `none` names nothing
public class Gunner : Unit
{
    public IDamageable target;
    public IDamageable other;
    public IDamageable none;
    public IUsable tool;
    public Unit ally;
    public Crate box;
    public List<IDamageable> all = new List<IDamageable>();
    public int ticks, sum, weighed, used, kinds, armors, found;

    [Simulate]
    void Tick()
    {
        ticks++;
        if (all.Count == 0)
        {
            all.Add(target);
            all.Add(other);
            all.Add(ally);
            all.Add(this);
        }
        // The Crate's TakeDamage, then the Harvester's override through a parameter; none of either for `none`
        target?.TakeDamage(1, this);
        none?.TakeDamage(5, this);
        Hit(other, 3);
        Hit(none, 9);
        sum = 0;
        foreach (var d in all)
        {
            sum += d.Health; // expect: PCS0938
            armors += d.Armor;
        }
        weighed = Rules.Weigh(target, 2) + Rules.Weigh(none, 7);
        used += tool.Use(1); // expect: PCS0938
        // What class it is, and whether it is one
        if (other is Harvester h)
            kinds += h.carried + 10;
        if (target is Crate)
            kinds += 100;
        if (box is IDamageable a)
            armors += a.Armor;
        if (none != null || none is { } || none != default || target == default || target is not { })
            found += 100000;
        // Asked of another entity
        var asked = box.GetComponent<IUsable>();
        if (asked != null)
            used += asked.Use(2);
        if (box.TryGetComponent(out IDamageable boxed))
            found += boxed.Armor;
        if (ally.HasComponent<IUsable>())
            found += 1000;
        var usable = other as IUsable;
        if (usable == null)
            found += 10;
    }

    void Hit(IDamageable d, int amount)
    {
        if (d != null)
            d.TakeDamage(amount, this);
    }
}
