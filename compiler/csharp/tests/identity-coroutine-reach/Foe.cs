using PurrNet.Cheetah;
using UnityEngine;

public class Foe : SimulatedIdentity
{
    public int hp = 100;
    public int age;
    public bool mortal;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (mortal && age == 6) Destroy(gameObject);
    }

    public void TakeDamage(int by) => hp -= by;
}
