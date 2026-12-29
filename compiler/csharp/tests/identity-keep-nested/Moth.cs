using PurrNet.Cheetah;
using UnityEngine;

// Kept once a condition of the match's own says so, with braces and without
public class Moth : SimulatedIdentity
{
    public bool stays;
    public int age;

    [Simulate]
    void Tick()
    {
        age++;
        if (age == 1 && stays) transform.SetParent(null);
        if (age == 2 && stays) DontDestroyOnLoad(gameObject);
        else if (age == 3 && stays)
        {
            DontDestroyOnLoad(gameObject);
        }
    }
}
