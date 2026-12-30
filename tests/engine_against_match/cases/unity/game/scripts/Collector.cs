using PurrNet.Cheetah;
using UnityEngine;

// Picks up what is tagged as a coin
public class Collector : SimulatedIdentity
{
    public int coins;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (!other.CompareTag("Coin")) return;
        coins++;
        Destroy(other.gameObject);
    }
}
