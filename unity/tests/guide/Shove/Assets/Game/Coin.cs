using PurrNet.Cheetah;
using UnityEngine;

public partial class Coin : SimulatedIdentity
{
    public GameObject takenEffect;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        var who = other.GetComponent<Shover>();
        if (who == null) return;
        who.coins++;
        var at = transform.position;
        View(() => Instantiate(takenEffect, at, Quaternion.identity));
        Destroy(gameObject);
    }
}
