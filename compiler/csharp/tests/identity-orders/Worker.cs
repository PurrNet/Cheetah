// What the orders change: each worker's stamina and what it was healed by.

using PurrNet.Cheetah;

public class Worker : SimulatedIdentity
{
    public int stamina;
    public int healed;

    public void Tire(int by)
    {
        stamina -= by;
    }

    public void Heal(int by)
    {
        healed += by;
    }
}
