using PurrNet.Cheetah;
using UnityEngine;

public partial class Lamp : SimulatedIdentity
{
    public int hp;
    public Lamp other;
    public Dimmer dimmer;
    public Light bulb;
    public GameObject panel, target; // only a view turns either: Unity's own

    void Off() => gameObject.SetActive(false);
    [Command, WithOwnership] void TurnOff() => Off();

    // ---- In a view ----

    [View] void Calls() => Off();                                       // expect: PCS0553
    [View] void Hands() => Turns.Turn(gameObject, false);               // expect: PCS0553
    [View] void HandsOther() => Turns.Through(other.gameObject);        // expect: PCS0553
    [View] void Extends() => gameObject.Ask();                          // expect: PCS0553
    [View] void HandsLocal() { var obj = other.gameObject; Turns.Turn(obj, false); } // expect: PCS0553
    [View] void HandsAny() => Turns.Any(this, false);                   // expect: PCS0553
    [View] void Disables() => Turns.Disable(other);                     // expect: PCS0553
    [On<Hit>, Local] void Heard(Hit hit) => Turns.Turn(gameObject, false); // expect: PCS0553

    // A method only a view calls is said at the view's line alone, and plain C#'s call of one the simulation runs as
    // any such call is: neither gets the warning a plain `SetActive` does (PCS0944)
    void Blink() => gameObject.SetActive(false);
    [View] void Blinks() => Blink();                                    // expect: PCS0553
    void Start() => Off();                                              // expect: PCS0506

    // What only shows, and a command, which the server runs
    [View]
    void Shows()
    {
        Turns.Show(panel, hp > 0);
        target.SetActive(hp > 0);
        if (hp < 0) TurnOff();
    }

    // ---- In simulated code ----

    [Simulate]
    void OnTick()
    {
        hp -= 1;
        View(() => Turns.Turn(gameObject, false));                      // expect: PCS0553
        View(() => Off());                                              // expect: PCS0553
        View(() => Turns.Show(panel, hp > 0));
        Turns.Any(other, false);                                        // expect: PCS0510
        Turns.Each(other);                                              // expect: PCS0510
        Turns.Disable(other);                                           // expect: PCS0510
        Turns.Fade(other.gameObject);                                   // expect: PCS0510
        dimmer.Dim(other.gameObject);                                   // expect: PCS0510
        Turns.Either(other.gameObject);                                 // expect: PCS0510
        Turns.Either(Camera.main.gameObject);                           // expect: PCS0548
        bulb.enabled = target.activeSelf;                               // expect: PCS0548
        if (target.activeSelf) hp += 1;                                 // expect: PCS0542
    }
}
