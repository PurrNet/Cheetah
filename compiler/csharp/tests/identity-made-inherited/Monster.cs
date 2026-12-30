using PurrNet.Cheetah;

public class Monster : SimulatedIdentity
{
    public int wave, roars, hits;

    public void Begin(int to) { wave = to; }
    public void Roar() { roars++; }
    public virtual void Attack() { hits++; }
}
