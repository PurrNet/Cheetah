using UnityEngine;
using PurrNet.Cheetah;

// Plain-C# MonoBehaviour subscribing directly via PurrEvents and SimulatedIdentity.Subscribe:
// built-in events emit [Embed] taps (predicted, verified, or both for a runtime bool; scoped `with Fighter`
// when subscribed on a concrete SimulatedIdentity subclass, untargeted otherwise), while user events (`Hit`)
// emit one that only notes that C# hears them, because purrc --embed taps them automatically.
public class Hud : MonoBehaviour
{
    public Fighter fighter;
    public SimulatedIdentity anyIdentity;
    public bool verifiedSpawn;
    public int count;

    void OnEnable()
    {
        PurrEvents.Subscribe<Hit>(OnHit);
        PurrEvents.Subscribe<Hit>(OnHitVerified, verified: true);
        PurrEvents.Subscribe<Events.PlayerJoined>(OnJoined);
        PurrEvents.Subscribe<Events.PlayerLeft>(OnLeft, verified: true);
        PurrEvents.Subscribe<Events.Spawned>(OnAnySpawned, verifiedSpawn);
        PurrEvents.Subscribe<Events.Destroyed>(OnAnyDestroyed);
        if (fighter != null)
        {
            fighter.Subscribe<Hit>(OnFighterHit);
            fighter.Subscribe<Events.Shown>(OnFighterShown);
        }
        if (anyIdentity != null)
            anyIdentity.Subscribe<Events.Hidden>(OnAnyHidden);
    }

    void OnDisable()
    {
        PurrEvents.Unsubscribe<Hit>(OnHit);
        PurrEvents.Unsubscribe<Hit>(OnHitVerified, verified: true);
        PurrEvents.Unsubscribe<Events.PlayerJoined>(OnJoined);
        PurrEvents.Unsubscribe<Events.PlayerLeft>(OnLeft, verified: true);
        PurrEvents.Unsubscribe<Events.Spawned>(OnAnySpawned, verifiedSpawn);
        PurrEvents.Unsubscribe<Events.Destroyed>(OnAnyDestroyed);
        if (fighter != null)
        {
            fighter.Unsubscribe<Hit>(OnFighterHit);
            fighter.Unsubscribe<Events.Shown>(OnFighterShown);
        }
        if (anyIdentity != null)
            anyIdentity.Unsubscribe<Events.Hidden>(OnAnyHidden);
    }

    void OnHit(Hit h) => count += h.amount;
    void OnHitVerified(Hit h) => count += h.amount;
    void OnJoined(Events.PlayerJoined e) => count++;
    void OnLeft(Events.PlayerLeft e) => count--;
    void OnAnySpawned() => count++;
    void OnAnyDestroyed() => count--;
    void OnFighterHit(Hit h) => count += h.amount;
    void OnFighterShown() => count++;
    void OnAnyHidden(Events.Hidden h) => count--;
}
