using UnityEngine;
using UnityEngine.UI;

// The score and its words: it holds a Text, and the spawner keeps one in a field.
public class Board : MonoBehaviour
{
    public Text label;
    public int score;

    void Update()
    {
        label.text = "Score: " + score;
    }
}
