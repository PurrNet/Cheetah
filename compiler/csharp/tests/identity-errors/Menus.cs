// `Session.Disconnected` is plain C#'s, a menu's. A simulated class subscribes in a method Unity runs, and the
// simulation's code hears `[On<Events.Disconnected>, Local]`

using PurrNet.Cheetah;
using UnityEngine;

public class Menus : SimulatedIdentity
{
    void OnEnable() => Session.Disconnected += Said;
    void OnDisable() => Session.Disconnected -= Said;

    static void Said(DisconnectReason reason, string message) => Debug.LogWarning(message);

    [Simulate]
    void Tick()
    {
        Session.Disconnected += Said; // expect: PCS0506
    }

    [View]
    void Look()
    {
        Session.Disconnected += Said; // Plain C# too
    }

    [On<Events.Connected>, Local]
    static void Arrived(Events.Connected connected)
    {
        Session.Disconnected += (reason, message) => Debug.LogWarning(message); // expect: PCS0506
    }
}
