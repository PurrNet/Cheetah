using PurrNet.Cheetah;
using UnityEngine;

// A class that isn't `partial` has no part for a shown line: its field is a spawner's, as it was.
public class Thrower : SimulatedIdentity
{
    public GameObject rock;

    [Simulate]
    void Throw() => Instantiate(rock, transform.position, Quaternion.identity);
}
