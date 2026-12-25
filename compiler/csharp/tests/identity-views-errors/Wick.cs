// A lambda of View's refuses what a class's [View] does (Lamp.cs), PCS0553, saying to do it outside the `View`: it is
// plain C# on each machine as a view is, and its `Destroy` of the simulated object, PCS0543, saying to call it before the
// `View`. What only shows (`model`, `panel`) is allowed there.
using UnityEngine;
using PurrNet.Cheetah;

public partial class Wick : SimulatedIdentity
{
    public int burnt;
    public Transform model;
    public GameObject panel;

    [On<Poke>] void Struck(Poke p) { burnt++; View(() => transform.position = Vector3.zero); } // expect: PCS0553
    [On<Poke>] void Dimmed(Poke p) { View(() => gameObject.SetActive(false)); }  // expect: PCS0553
    [On<Poke>] void Stilled(Poke p) { View(() => enabled = false); }             // expect: PCS0553
    [On<Poke>] void Doubled(Poke p) { View(() => Instantiate(gameObject)); }     // expect: PCS0553
    [On<Poke>] void Burnt(Poke p) { View(() => Destroy(gameObject, 1f)); }      // expect: PCS0543
    [On<Poke>] void Flared(Poke p) { View(() => { model.localPosition = Vector3.up; panel.SetActive(burnt > 2); }); }
}
