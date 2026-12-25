using PurrNet.Cheetah;
using UnityEngine;

// One of the game's own data handed to plain C#, which would keep an object of its own: a `View` is handed what
// it needs of the value, worked out on the line before.
public class Board : MonoBehaviour
{
    public void Show(Label label) { }
}

public partial class Shower : SimulatedIdentity
{
    public Label shown = new Label();
    public Board board;

    [Simulate]
    void Update()
    {
        View(() => board.Show(shown)); // expect: PCS0544
    }
}
