// What PCS0548 offers a line besides the wrap: a [View] method first where the line sets something, which may be there to
// match the class's fields all the time, and none where it plays once (a sound, a trigger). A helper is told [ViewCall] first,
// as one called under an `if` (Burn) shows only then; one that is handed a value (Cook) can't be a [View] as it is.
using PurrNet.Cheetah;
using UnityEngine;

public class Oven : SimulatedIdentity
{
    public float heat;
    public Light lamp;
    public AudioSource hiss;
    public GameObject glow;
    public GameObject flash;
    public AudioSource alarm;

    [OnChanged(nameof(heat))]
    void OnHeat(float now)
    {
        lamp.intensity = now; // expect: PCS0548
        hiss.Play(); // expect: PCS0548
        Cook(now);
    }

    void Cook(float at) => lamp.range = at; // expect: PCS0548

    [On<Events.Spawned>]
    void Begin() => glow.SetActive(heat > 3f); // expect: PCS0548

    [Simulate]
    void Tick()
    {
        if (heat > 9f)
            Burn();
    }

    void Burn()
    {
        flash.SetActive(true); // expect: PCS0548
        alarm.Play(); // expect: PCS0548
    }
}
