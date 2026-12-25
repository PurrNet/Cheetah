using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages, unmarked, changing what the simulation owns, whose forms run as each would marked: each is told
// its form, which its fix writes at once (says.expected)
public class Keeper : SimulatedIdentity
{
    public int hp;
    public float age;

    void Start()
    {
        hp = 10; // expect: PCS0506
    }

    void Update()
    {
        age += Time.deltaTime; // expect: PCS0506
    }
}
