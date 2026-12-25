using UnityEngine;
using UnityEngine.UI;

// Whether the game is over, and the words that say so: it holds a Text, and the spawner reads it.
public class Game : MonoBehaviour
{
    public static Game Instance;
    public Text label;
    public bool over;

    void Awake()
    {
        Instance = this;
    }

    void Update()
    {
        label.text = over ? "Game over" : "";
    }
}
