using PurrNet.Cheetah;
using UnityEngine;

public class Fighter : SimulatedIdentity
{
    public int hp = 20;
    public int guard;
    public int energy = 3;
    public int rested;

    public void Hit(int amount)
    {
        hp -= amount;
    }

    public void Guard(int amount)
    {
        guard += amount;
    }

    public void Spend(int amount)
    {
        energy -= amount;
    }

    public void Rest()
    {
        rested++;
    }
}
