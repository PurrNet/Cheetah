using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A GameObject field simulated code turns off or on, or asks whether it is on, is the match's, whatever its object is and
// however the code gets to it: by its name, a local, a loop, an element, a list's lambda, a helper it is handed to. Each
// field here is named by simulated code in one way alone.
public partial class Doors : SimulatedIdentity
{
    public int ticks;
    public GameObject named, asked, maybe, kept, handed, extended, below, wrapped;
    public GameObject left, right;
    public GameObject[] elements;
    public List<GameObject> looped, each, found;

    // Only this machine's code turns these: Unity's own, no part of the match
    public GameObject panel, flash, spark, menu;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        named.SetActive(ticks % 2 == 0); // expect: PCS0938
        if (asked.activeInHierarchy) ticks += 1;
        maybe?.SetActive(false);
        var door = kept;
        door.SetActive(false); // expect: PCS0938
        Hide(handed);
        extended.Shut();
        Close();
        (ticks > 3 ? left : right).SetActive(false); // expect: PCS0938
        elements[0].SetActive(false); // expect: PCS0938
        foreach (var one in looped)
            one.SetActive(true); // expect: PCS0938
        each.ForEach(one => one.SetActive(false));
        if (found.Count(one => one.activeSelf) > 1) ticks += 1;
        View(() => flash.SetActive(true));
        Sparkle();
    }

    static void Hide(GameObject obj) => obj.SetActive(false); // expect: PCS0938

    void Close() => below.SetActive(false); // expect: PCS0938

    // This machine's, in simulated code: written so
    [ViewCall] void Sparkle() { spark.SetActive(true); Flicker(); }
    void Flicker() => spark.SetActive(false);

    // A view may ask of the match's
    [View]
    void Show()
    {
        panel.SetActive(named.activeSelf);
        Hide(panel);
    }

    void Start() => menu.SetActive(false);
}

public static class Shutting
{
    public static void Shut(this GameObject obj) { if (obj.activeSelf) obj.SetActive(false); } // expect: PCS0938
}
