using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

// The facts name each of Unity's own objects this machine's code may turn off (`hides`), so the build can say where the
// object the Inspector puts there has a collider the match keeps
public partial class Racket : SimulatedIdentity
{
    public bool raised;
    // Turned off in a [View]: by itself, through its Transform and a component, with `?.` and a cast, a property's, an
    // array's and a list's; in a `View(...)`; and in plain C# the simulation never runs
    public GameObject stickUp;
    public Transform blade;
    public Renderer mark;
    public GameObject maybe;
    public Renderer badge;
    [field: SerializeField] public GameObject Handle { get; private set; }
    public GameObject[] poses;
    public GameObject[] stances;
    public List<Transform> trails;
    public GameObject glow;
    public GameObject shadow;
    // Turned off by a class derived from it (BigRacket) and by one of the game's own (Menu)
    public GameObject handleGuard;
    public GameObject banner;
    // Only ever turned on; only asked; one whose children alone are turned off; one another's field of the name is; and the
    // match's own to turn off, whose turn is every machine's
    public GameObject cheer;
    public GameObject asked;
    public Transform rack;
    public GameObject panel;
    public Stick partner;

    [Simulate]
    void Swing()
    {
        raised = !raised;
        View(() => glow.SetActive(raised));
        partner.gameObject.SetActive(raised); // expect: PCS0938
    }

    [View]
    void ShowPose()
    {
        stickUp.SetActive(raised);
        blade.gameObject.SetActive(!raised);
        this.mark.gameObject.SetActive(false);
        maybe?.SetActive(false);
        ((Component)badge).gameObject.SetActive(false);
        Handle.SetActive(raised);
        for (int i = 0; i < poses.Length; i++) poses[i].SetActive(i == 0);
        stances?[0]?.SetActive(false);
        foreach (var trail in trails) trail.gameObject.SetActive(raised);
        cheer.SetActive(true);
        if (asked.activeSelf) cheer.SetActive(true);
        foreach (Transform hung in rack) hung.gameObject.SetActive(raised);
    }

    void OnBecameInvisible() => shadow.SetActive(false);
}
