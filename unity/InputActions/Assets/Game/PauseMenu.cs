using UnityEngine;
using UnityEngine.InputSystem;

// Escape and the panel's Resume button. Plain C#: it asks the match, and shows what the match says
public class PauseMenu : MonoBehaviour
{
    public MatchPause match;
    public GameObject panel;

    void Update()
    {
        if (Keyboard.current != null && Keyboard.current.escapeKey.wasPressedThisFrame) match.SetPaused(!match.paused);
        if (panel.activeSelf != match.paused) panel.SetActive(match.paused);
    }

    public void Resume() => match.SetPaused(false);
}
