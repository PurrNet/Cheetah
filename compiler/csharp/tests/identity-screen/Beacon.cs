using PurrNet.Cheetah;
using UnityEngine;

// What nobody owns asks the host's screen: said once (PCS0935)
public class Beacon : SimulatedIdentity
{
    public float across;

    [Simulate] public void OnTick() // expect: PCS0935
    {
        across = Input.mousePosition.x / Screen.width;
    }
}
