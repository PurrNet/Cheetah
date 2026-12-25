using PurrNet.Cheetah;
using UnityEngine;

// Subscribed by another object, and reads the one it is handed; off from its first tick, and a raise still calls its
// method, as C# calls a method of an object that is off
public class Echo : SimulatedIdentity
{
    public int heard;
    public int hpSeen;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        gameObject.SetActive(false);
    }

    public void Heard(Combatant dead)
    {
        heard += 1;
        hpSeen = dead.hp;
        TurnManager.Order = TurnManager.Order * 10 + 4;
    }
}
