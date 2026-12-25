// Refusals for local lifecycle handlers and plain-C# event subscriptions (PCS0553, PCS0584).
using UnityEngine;
using PurrNet.Cheetah;

public struct Hit : IEvent { public int amount; }

[Local]
public struct LocalFlash : IEvent { public int level; }

public class BadIdentity : SimulatedIdentity
{
    public int hp;
    [Local] public int shown;

    [On<Events.Enabled>, Local]
    void OnEnabledCustom() { shown += 1; } // expect: PCS0553

    [On<Events.Disabled>, Local]
    void OnDisabledCustom() { shown -= 1; } // expect: PCS0553

    [On<Events.EarlySpawned>, Local]
    void OnEarlyCustom() { shown = 1; } // expect: PCS0553

    [On<Events.Enabled>, Local]
    void OnEnable() { shown += 1; } // expect: PCS0584

    [On<Events.Disabled>, Local]
    void OnDisable() { shown -= 1; } // expect: PCS0584

    [On<Events.Destroyed>, Local]
    void OnDestroy() { shown = 0; } // expect: PCS0584

    [Simulate]
    void BadSimulate()
    {
        PurrEvents.Subscribe<Hit>(OnHit); // expect: PCS0553
        Subscribe<Hit>(OnHit);            // expect: PCS0553
    }

    [On<Hit>]
    void BadOn(Hit h)
    {
        PurrEvents.Unsubscribe<Hit>(OnHit); // expect: PCS0553
        hp -= h.amount;
    }

    void OnHit(Hit h) { shown += h.amount; }
}

public class BadHud : MonoBehaviour
{
    public BadIdentity target;

    void OnEnable()
    {
        PurrEvents.Subscribe<Events.Enabled>(Noop);      // expect: PCS0553
        PurrEvents.Subscribe<Events.Disabled>(Noop);     // expect: PCS0553
        PurrEvents.Subscribe<Events.EarlySpawned>(Noop); // expect: PCS0553
        PurrEvents.Subscribe<Events.Connected>(Noop);    // expect: PCS0553
        PurrEvents.Subscribe<LocalFlash>(Noop);          // expect: PCS0553
        if (target != null)
        {
            target.Subscribe<Events.Enabled>(Noop);      // expect: PCS0553
            target.Subscribe<Events.Disabled>(Noop);     // expect: PCS0553
        }
    }

    void Noop() { }
}
