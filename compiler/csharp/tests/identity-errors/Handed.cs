using PurrNet.Cheetah;
using UnityEngine;

// A GameObject parameter that a call hands one of Unity's own objects to stays Unity's: what is
// refused of its turn and its read names that call
public partial class Handed : SimulatedIdentity
{
    public GameObject crate;
    public int seen;

    [Simulate]
    void Update()
    {
        Shelve(crate);
        Glow(crate);
    }

    // `lamp` is asked for its Light, which only Unity has: it is Unity's own object, and so is what it hands on
    void Glow(GameObject lamp)
    {
        View(() => lamp.GetComponent<Light>().intensity = 2); // expect: PCS0544
        Shelve(lamp); // expect: PCS0543
    }

    void Shelve(GameObject obj)
    {
        if (!obj.activeSelf) return; // expect: PCS0542
        View(() => obj.SetActive(false)); // expect: PCS0544
        seen += 1;
    }
}
