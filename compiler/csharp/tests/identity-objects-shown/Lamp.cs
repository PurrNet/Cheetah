using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

public partial class Lamp : SimulatedIdentity
{
    // Only `View(...)` and plain C# name these: Unity's own objects, no part of the component. A line of simulated
    // code that names one only as a View could is refused (PCS0548) and decides nothing: the field is what it is
    // once the line is wrapped
    public GameObject glow;
    public GameObject[] hearts;
    public List<GameObject> panels;
    public Transform sparks;
    // A line of the simulation's reads each of these: the entity it is of, in every line
    public GameObject target;
    public Transform socket;
    public int hp = 3;
    public bool lit;
    public Vector3 at;

    // Plain C#, which the simulation never runs: it makes nothing the simulation's
    void Start()
    {
        if (glow == null) return;
        glow.SetActive(false);
        foreach (var panel in panels) panel.transform.localScale = Vector3.one;
    }

    [Simulate]
    void Tick()
    {
        hp -= 1;
        lit = hp > 0;
        // Unity's objects, as they would be with no entity behind any GameObject: written in `View(...)`, which each
        // machine runs once the tick has run
        View(() => glow.SetActive(lit));
        View(() => { for (int i = 0; i < hearts.Length; i++) hearts[i].SetActive(i < hp); });
        View(() => { foreach (var panel in panels) panel.SetActive(false); });
        View(() => Hide(glow));
        View(() => sparks.GetComponent<ParticleSystem>().Play());
        // Entities: the simulation's own lines, with a local made from one and a function of two
        if (target != null) at = target.transform.localPosition;
        var aim = target;
        if (Same(aim, socket.gameObject)) hp += 1;
        if (Nearer(target, socket.gameObject) == target) hp += 1;
        if (Aimed(this)) hp += 1;
    }

    // Reads a field that is an entity: the simulation's function, though the field was Unity's until it was found
    static bool Aimed(Lamp lamp)
    {
        var aimed = lamp.target;
        return aimed != null;
    }

    // Asks what only Unity has of what it is handed: plain C#, which a View calls
    static void Hide(GameObject shown) => shown.SetActive(false);

    // Asks nothing Unity alone has: the simulation's functions, of entities
    static bool Same(GameObject a, GameObject b) => a == b;
    static GameObject Nearer(GameObject a, GameObject b) => a.transform.localPosition.x < b.transform.localPosition.x ? a : b; // expect: PCS0938
}
