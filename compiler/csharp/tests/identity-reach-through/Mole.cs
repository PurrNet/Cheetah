using PurrNet.Cheetah;
using UnityEngine;

public class Mole : SimulatedIdentity
{
    public int hp;
    public float fellAt;
    public int falls;

    // Called by others: changes its own fields alone, and calls a method of its own that reads its place
    public void Hit(int amount)
    {
        hp -= amount;
        if (hp <= 0)
            Fall();
    }

    // Reads its place in the world, through Hit for whoever hit it
    void Fall()
    {
        fellAt = transform.position.y;
        falls += 1;
        hp = 3;
    }
}
