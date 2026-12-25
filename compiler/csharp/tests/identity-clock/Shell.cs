// What is destroyed later: the shell itself, and the smoke it left, which goes after the shell that asked.

using PurrNet.Cheetah;
using UnityEngine;

public class Shell : SimulatedIdentity
{
    public Smoke smoke;
    public float lifetime = 0.2f;
    public int age;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age != 2) return;
        if (smoke != null)
        {
            Destroy(smoke.gameObject, 0.5f);
            // Asked twice: the second finds it gone, and destroys nothing
            Destroy(smoke.gameObject, 0.9f);
        }
        Destroy(gameObject, lifetime);
    }
}
