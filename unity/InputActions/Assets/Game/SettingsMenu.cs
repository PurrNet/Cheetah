using UnityEngine;

// A menu of this player's own: the match goes on, and their game's keys rest while it is open
public class SettingsMenu : MonoBehaviour
{
    public GameObject panel;

    public void Open()
    {
        panel.SetActive(true);
        InputManager.Instance.Controls.Player.Disable();
    }

    public void Close()
    {
        panel.SetActive(false);
        InputManager.Instance.Controls.Player.Enable();
    }
}
