using PurrNet.Cheetah;
using UnityEngine;

// Reads the blinker through a reference, calls it while it is off, and turns it on; turns the lamp, a GameObject
// field, off and on by a value the code works out.
public class Partner : SimulatedIdentity
{
    public Blinker blinker;
    public GameObject lamp;
    public int age, offSeen, lampOff;

    [Simulate]
    void Update()
    {
        age += 1;
        if (!blinker.gameObject.activeSelf)
        {
            offSeen += 1;
            blinker.Bump(); // expect: PCS0938
        }
        if (age == 6) blinker.gameObject.SetActive(true);
        if (lamp == null) return;
        if (!lamp.activeInHierarchy) lampOff += 1;
        lamp.SetActive(age % 2 == 0);
    }
}
