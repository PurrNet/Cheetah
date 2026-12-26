using PurrNet.Cheetah;
using UnityEngine;

// A GameObject only a View and plain C# name is Unity's object, not an entity: its line is written in `View(...)`, which
// the class needs `partial` for. One simulated code turns, or asks whether it is on, is the match's (tests/
// identity-active-fields); but the object of a component of Unity's isn't, and a line that would hand the simulation what
// Unity answers of it is refused in the words of what was asked. (Its tag is the simulation's to
// answer, and asking it makes the object the entity it is of: tests/identity-tags; its layer too.)
public class Panels : SimulatedIdentity // expect: PCS0540
{
    public GameObject panel;
    public Light lamp;
    public Light[] hearts;
    public int seen;

    [Simulate]
    void Off() => View(() => panel.SetActive(false));

    [Simulate]
    void On()
    {
        if (lamp.gameObject.activeSelf) seen += 1; // expect: PCS0542
    }

    // The same asked of what a list holds
    [Simulate]
    void Each()
    {
        if (hearts[0].gameObject.activeSelf) seen += 1; // expect: PCS0542
        foreach (var heart in hearts)
            if (heart.gameObject.activeSelf) seen += 1; // expect: PCS0542
    }

    // Plain C#, which the simulation never runs: no line of the simulation's
    void Start() { if (panel != null) panel.SetActive(true); }
}
