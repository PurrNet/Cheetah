using UnityEngine;

public class Menu : MonoBehaviour
{
    public UnityEngine.UI.Text text;

    void Update() => text.text = Lobby.joined ? $"{Lobby.score}" : $"{Lobby.why} ({Lobby.reason}, {Lobby.left})";
}
