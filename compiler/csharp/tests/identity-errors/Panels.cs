using PurrNet.Cheetah;
using UnityEngine;

// A GameObject only a View turns, and the simulation's code asks whether it is on, is Unity's object, not an entity: a
// line that only reaches it is written in `View(...)`, which the class needs `partial` for, and a line that would
// hand the simulation what Unity answers is refused in the words of what was asked. (Its tag is the simulation's to
// answer, and asking it makes the object the entity it is of: tests/identity-tags; its layer too.)
public class Panels : SimulatedIdentity // expect: PCS0540
{
    public GameObject panel;
    public GameObject[] hearts;
    public int seen;

    [Simulate]
    void Off() => View(() => { panel.SetActive(false); hearts[0].SetActive(false); });

    [Simulate]
    void On()
    {
        if (panel.activeSelf) seen += 1; // expect: PCS0542
    }

    // The same asked of what a list holds
    [Simulate]
    void Each()
    {
        if (hearts[0].activeSelf) seen += 1; // expect: PCS0542
        foreach (var heart in hearts)
            if (heart.activeSelf) seen += 1; // expect: PCS0542
    }

    // Plain C#, which the simulation never runs: no line of the simulation's
    void Start() { if (panel != null) panel.SetActive(true); }
}
