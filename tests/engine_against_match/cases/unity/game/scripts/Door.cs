using PurrNet.Cheetah;
using UnityEngine;

// Opens while something is before it, by a trigger, and shuts after
public class Door : SimulatedIdentity
{
    public Transform leaf;
    public Vector3 open = new Vector3(0, 3, 0);
    public bool taggedOnly;
    public int inside;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) { if (!taggedOnly || other.CompareTag("Coin")) inside++; }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) { if (!taggedOnly || other.CompareTag("Coin")) inside--; }

    [Simulate]
    void FixedUpdate()
    {
        leaf.localPosition = Vector3.MoveTowards(leaf.localPosition, inside > 0 ? open : Vector3.zero, 5 * Match.deltaTime);
    }
}
