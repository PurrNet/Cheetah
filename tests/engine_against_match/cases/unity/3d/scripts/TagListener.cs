using PurrNet.Cheetah;
using UnityEngine;

// Asks who it touched: by tag, by layer, by script
public class TagListener : SimulatedIdentity
{
    public int coins, enemies, scripts, others;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.CompareTag("Coin")) coins++;
        else if (other.gameObject.layer == 10) enemies++;
        else others++;
        if (other.TryGetComponent(out Listener it)) scripts++;
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        if (collision.gameObject.CompareTag("Coin")) coins++;
        else if (collision.gameObject.layer == 10) enemies++;
        else others++;
        if (collision.gameObject.TryGetComponent(out Listener it)) scripts++;
    }
}
