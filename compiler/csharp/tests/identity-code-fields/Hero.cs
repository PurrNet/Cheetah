using PurrNet.Cheetah;

public class Hero : SimulatedIdentity
{
    public float maxHealth = 100;
    public float speed = 1;
    public int alerts;
    public int hits;

    public void Alert() { alerts += 1; }
    public void Hit(int amount) { hits += amount; }
}
