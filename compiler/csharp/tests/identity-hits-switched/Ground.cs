// The floor: it hears the Boot, a trigger, come in and leave, and each names the Boot's collider, the leaving too, which
// comes as that collider is made solid again.

using PurrNet.Cheetah;
using UnityEngine;

public class Ground : SimulatedIdentity
{
    public int boots, left;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.GetComponent<Boot>() != null)
            boots += 1;
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other)
    {
        if (other.GetComponent<Boot>() != null)
            left += 1;
    }
}
