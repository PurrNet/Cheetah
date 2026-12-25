using PurrNet.Cheetah;
using UnityEngine;

public class Health : SimulatedIdentity
{
    public int hp;
    public int hits;
    public int order;

    public void Heal(int amount) { hp += amount; }

    // Private: Unity calls it by its name all the same
    void OnHit() { hits++; }

    void Mark() { order = order * 10 + 1; }
}
