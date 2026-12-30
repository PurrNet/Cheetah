// `Session.Disconnected`, `Session.players` and `await Session.JoinAsync(code)` are plain C#'s, a menu's. A simulated class
// has them in a method Unity runs, and the simulation's code hears `[On<Events.Disconnected>, Local]`

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct Cursor : IPacket
{
    public Vector2 at;
    public byte[] trail;
}

public class Menus : SimulatedIdentity
{
    void OnEnable() => Session.Disconnected += Said;
    void OnDisable() => Session.Disconnected -= Said;

    static void Said(DisconnectReason reason, string message) => Debug.LogWarning(message);
    static void Came(PlayerID player) => Debug.Log(player);
    static void Room(string room) => Debug.Log(room);

    // A button's
    public async void Join()
    {
        Session.PlayerJoined += Came;
        Session.RoomChanged += Room;
        var result = await Session.JoinAsync("ABCDEF", scene: "Race");
        if (!result.ok) Debug.LogWarning(result.message);
        else Debug.Log(Session.players.Count);
    }

    [Simulate]
    void Tick()
    {
        Session.Disconnected += Said; // expect: PCS0506
        Session.PlayerJoined += Came; // expect: PCS0506
        Session.RoomChanged += Room; // expect: PCS0506
        int count = Session.players.Count; // expect: PCS0506
        Session.OpenAsync(); // expect: PCS0506
        Session.JoinAsync("ABCDEF"); // expect: PCS0506
        Session.SendPacket(new Cursor()); // expect: PCS0506
        Session.Subscribe<Cursor>(Pointed); // expect: PCS0506
        Session.Unsubscribe<Cursor>(Pointed); // expect: PCS0506
    }

    static void Pointed(PlayerID sender, Cursor cursor) => Debug.Log(cursor.at);

    [View]
    void Look()
    {
        Session.Disconnected += Said; // Plain C# too
        Session.Subscribe<Cursor>(Pointed);
        Session.SendPacket(new Cursor { at = Vector2.up, trail = new byte[] { 1 } }, Session.players);
    }

    [On<Events.Connected>, Local]
    static void Arrived(Events.Connected connected)
    {
        Session.Disconnected += (reason, message) => Debug.LogWarning(message); // expect: PCS0506
    }
}
