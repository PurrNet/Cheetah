using UnityEngine;

// What a struct's method asks of an object it is handed, and changes of it: its layer and its tag. It runs for no object
// of its own, so it is handed none beside the World.
public struct Probe
{
    public int layer;

    public bool OnLayer(Transform of) => of.gameObject.layer == layer;

    // ...and through a static function, which is handed none either
    public bool Foe(GameObject of) => of.CompareTag("Foe") || Checks.Boss(of);

    public void Lift(GameObject of) => of.layer = layer;

    public void Mark(GameObject of) => of.tag = "Foe";
}
