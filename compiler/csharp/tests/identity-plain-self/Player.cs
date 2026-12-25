// A plain script's own object, turned off by its own method, which a simulated class's View calls. The script is no
// identity, so its `gameObject` is Unity's object, not an entity, and a View is no line of the simulation's: the game
// turns nothing of the match, and its Purr has no turning (no Enabling, no Inactive). (A simulated line that calls
// `hud.Hide()` itself is refused, PCS0548, with this View as its fix.)

using PurrNet.Cheetah;
using UnityEngine;

public class Hud : MonoBehaviour
{
    public void Hide() { gameObject.SetActive(false); }
}

public partial class Player : SimulatedIdentity
{
    public Hud hud;
    public int hp = 3;

    [Simulate]
    void Tick()
    {
        hp -= 1;
        if (hp == 0) View(() => hud.Hide());
    }
}
