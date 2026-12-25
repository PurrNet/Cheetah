using UnityEngine;

// One of Unity's own scripts, no part of the match: it turns off its own panel and a racket's banner
public class Menu : MonoBehaviour
{
    public Racket racket;
    public GameObject panel;

    void Update()
    {
        panel.SetActive(false);
        racket.banner.SetActive(false);
    }
}
