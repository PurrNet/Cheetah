// A [View] is called by nobody: the call is what has to go, never "move it to a helper"
using PurrNet.Cheetah;
using UnityEngine;

public class Viewed : SimulatedIdentity
{
    public bool open;
    public GameObject door;

    [OnChanged(nameof(open))]
    void OnOpen() => Show(); // expect: PCS0106

    [View]
    void Show() => door.SetActive(open);
}
