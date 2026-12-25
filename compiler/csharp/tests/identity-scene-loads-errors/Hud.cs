// A load from a [View] method, which runs on this machine alone

using PurrNet.Cheetah;
using UnityEngine.SceneManagement;

public partial class Hud : SimulatedIdentity
{
    [View]
    void Show() => SceneManager.LoadScene("Hud"); // expect: PCS0553
}
