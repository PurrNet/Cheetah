using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A stick with a blade for each pose. No other line of the simulation's uses these fields: that it turns what is in them
// makes them the match's
public partial class Stick : SimulatedIdentity
{
    public GameObject up, down;
    public GameObject none;             // Holds nothing: nothing is turned
    public List<GameObject> pair;
    public List<GameObject> spares;
    public GameObject handed;
    public GameObject glow;             // Only a view turns it: Unity's own
    public GameObject place;            // Its place is read too
    public bool raised;
    public int ticks;
    public float height;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 3) Raise(true);
        if (ticks == 6) Raise(false);
        if (place != null) { place.SetActive(raised); height = place.transform.localPosition.y; }
        View(() => glow.SetActive(raised));
    }

    void Raise(bool on)
    {
        raised = on;
        up.SetActive(on); // expect: PCS0938
        down.SetActive(!on); // expect: PCS0938
        none?.SetActive(on);
        foreach (var blade in pair) blade.SetActive(!on); // expect: PCS0938
        spares[0].SetActive(!on); // expect: PCS0938
        Turns.Show(handed, !on);
        if (!up.activeSelf) height = 0;
    }

    [Command, WithOwnership]
    void PutAway() => spares.ForEach(s => s.SetActive(false)); // expect: PCS0938
}
