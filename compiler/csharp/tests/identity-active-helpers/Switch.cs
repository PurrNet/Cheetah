using PurrNet.Cheetah;
using UnityEngine;

// Turns its lamps off in its third tick and on in its sixth, each another way. `none` is no lamp: nothing is turned.
public class Switch : SimulatedIdentity
{
    public Lamp extended, asked, given, own, itself, named, none;
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 3) TurnAll(false);
        if (ticks == 6) TurnAll(true);
        if (ticks == 9) extended.gameObject.TurnBoth(asked.gameObject, false);
    }

    void TurnAll(bool on)
    {
        extended.gameObject.Turn(on);
        Turns.TurnAny(asked.gameObject, on);
        Turns.TurnAny(none?.gameObject, on);
        itself?.TurnOther(given.gameObject, on);
        TurnOwn(on);
        itself.Turn(on); // expect: PCS0938
        Turns.Turn(on: on, obj: named.gameObject);
    }

    void TurnOwn(bool on) => own.gameObject.SetActive(on); // expect: PCS0938
}
