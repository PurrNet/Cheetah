using PurrNet.Cheetah;
using UnityEngine;

// Plain C#: its listeners are Unity's, and it hears each Invoke as a shown line plays it
public class HealthBar : MonoBehaviour
{
    public Health shown;
    public int left;
    public bool over;

    void OnEnable()
    {
        shown.onHit.AddListener(Show);
        shown.onDeath.AddListener(() => over = true);
    }

    void Show(int hp)
    {
        left = hp;
    }
}
