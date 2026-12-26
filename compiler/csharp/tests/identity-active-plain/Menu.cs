// A script with no simulated class: Unity's own object, whatever it is on, and simulated ones by their class

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Menu : MonoBehaviour
{
    public Lamp lamp;
    public List<Lamp> lamps;
    public GameObject panel, unknown;
    public Lamp lampPrefab;
    Lamp ghost;
    readonly List<Lamp> ghosts = new List<Lamp>();

    void Update()
    {
        lamp.gameObject.SetActive(false); // expect: PCS0944
        foreach (var each in lamps) each.gameObject.SetActive(true); // expect: PCS0944
        lamps[0].gameObject.SetActive(true); // expect: PCS0944
        GetComponent<Lamp>().gameObject.SetActive(false); // expect: PCS0944

        // Through methods that turn what they are handed: at the call
        lamp.gameObject.Turn(false); // expect: PCS0944
        lamp?.gameObject.Turn(false); // expect: PCS0944
        Turns.Through(lamp.gameObject); // expect: PCS0944
        Turns.Any(lamp); // expect: PCS0944
        Fade(lamp.gameObject); // expect: PCS0944
        if (panel.TryGetComponent(out Lamp found)) found.gameObject.SetActive(false); // expect: PCS0944
        Turns.Darken(lamp); // (said in it, where it says `Lamp`)

        // Unity's own objects, and ones that may be
        gameObject.SetActive(true);
        panel.SetActive(true);
        panel.Turn(false);
        Turns.Through(panel);
        Turns.Any(this);
        unknown.SetActive(false);
        var one = lamp.gameObject;
        if (lamps.Count == 0) one = panel;
        one.SetActive(false);
    }

    void Fade(GameObject faded) => faded.SetActive(false);

    // A prefab, and the copies this script makes of it, are in no match
    void Start()
    {
        lampPrefab.gameObject.SetActive(false);
        ghost = Instantiate(lampPrefab);
        ghost.gameObject.SetActive(true);
        var made = Instantiate(lampPrefab);
        made.gameObject.SetActive(true);
        made.gameObject.Turn(true);
        ghosts.Add(made);
        foreach (var each in ghosts) each.gameObject.SetActive(true);
        ghosts.ForEach(each => each.gameObject.SetActive(true));
        Made().gameObject.SetActive(true);
        if (made.TryGetComponent(out Lamp copy)) copy.gameObject.SetActive(true);
        (lamps.Count == 0 ? lamp : made).gameObject.SetActive(true);
        Place(ghost);
    }

    Lamp Made() => ghosts[0];
    void Place(Lamp placed) => placed.gameObject.SetActive(true);
}

public static class Turns
{
    public static void Turn(this GameObject obj, bool on) => obj.SetActive(on);
    public static void Through(GameObject obj) => Turn(obj, false);
    public static void Any(Component any) => any.gameObject.SetActive(false);
    public static void Darken(Lamp lamp) => lamp.gameObject.SetActive(false); // expect: PCS0944
}
