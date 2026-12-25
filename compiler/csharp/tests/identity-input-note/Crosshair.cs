using PurrNet.Cheetah.Unity;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Crosshair : SimulatedIdentity
{
    [Local] public Vector3 shown;

    [View]
    void Show() => shown = Input.mousePosition;                 // this machine's mouse, this frame's
}
