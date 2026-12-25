using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

// The score and its words: it holds a Text, and the spawner keeps one in a field.
public partial class Board : SimulatedIdentity
{
    public Text label;
    public int score;

    [Simulate]
    void OnTick()
    {
        View(() => label.text = "Score: " + score);
    }
}
