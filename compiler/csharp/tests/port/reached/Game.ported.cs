using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

// Whether the game is over, and the words that say so: it holds a Text, and the spawner reads it.
public partial class Game : SimulatedIdentity
{
    public static Game Instance;
    public Text label;
    public bool over;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Instance = this;
    }

    [Simulate]
    void OnTick()
    {
        View(() => label.text = over ? "Game over" : "");
    }
}
