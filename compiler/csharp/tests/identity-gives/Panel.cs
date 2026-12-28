using PurrNet.Cheetah;
using UnityEngine;

// A property that gives Unity's own object stays plain C#'s
public class Panel : SimulatedIdentity
{
    public int score;
    [SerializeField, Local] GameObject panel;

    GameObject Shown => panel;

    [Simulate]
    void Count() => score++;

    [View]
    void Show() => Shown.SetActive(score > 1);
}
