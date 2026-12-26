using PurrNet.Cheetah;
using UnityEngine;

// What nobody owns asks the host's screen
public class Beacon : SimulatedIdentity
{
    public float across;

    [Simulate] public void OnTick()
    {
        across = Input.mousePosition.x / Screen.width;
    }
}
