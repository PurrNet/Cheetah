using PurrNet.Cheetah;

public class Attacker : SimulatedIdentity
{
    public Enemy target;
    public IHittable mark;
    public Crate crate;
    public int power;
    public int ticks;

    [Simulate]
    void Attack()
    {
        ticks += 1;
        if (target != null && ticks % 2 == 1)
            target.TakeDamage(power); // expect: PCS0903
        if (mark != null)
            mark.Hit(1); // expect: PCS0903
        if (crate != null)
            crate.Shove(2); // expect: PCS0903
    }
}
