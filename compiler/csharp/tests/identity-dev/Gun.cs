// What only a development build has: a command, a handler, a tick, a method, an event and whole
// classes marked [Dev], each `dev` in Purr, beside a game that plays without them.
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

[Dev] public struct Cheated : IEvent { public int amount; }

public partial class Gun : SimulatedIdentity
{
    public int ammo = 1;
    [Local] public int shown;

    [Simulate] void Fire() { if (ammo > 0) Spend(1); }
    void Spend(int count) => ammo -= count;

    [Dev, Command] public void GiveAmmo(int amount, [Sender] PlayerID sender = default) => Give(amount);
    [Dev] void Give(int amount)
    {
        Spend(-amount);
        Send(new Cheated { amount = amount });
    }
    [Dev, On<Cheated>] void OnCheated(Cheated cheated) => View(() => Debug.Log("cheated " + cheated.amount));
    [Dev, Simulate] void Refill() { if (ammo == 0) Give(5); }

    [Dev, Command, Local] void SetCounter(int value) => shown = value;
    [Dev, View] void DrawAmmo() => shown = ammo;
}

[Dev] public static class Cheats
{
    [Command] public static void Refill(Entity entity, ref Ammo ammo, [Sender] PlayerID sender) => ammo.left = Most;
    const int Most = 30;
    [On<Events.EarlySpawned>, With<Main>] static void SetUp(Events.EarlySpawned spawned) => Match.Spawn(new GunRange());
}

public struct Ammo : IComponent { public int left; }

// Plain C# calls what is dev from what is dev, and from what a release build's #if leaves out
public class Hud : MonoBehaviour
{
    public Gun gun;
    [Dev, Command, Local] void ShowAmmo(string text) => Debug.Log(text);
    [Dev, Command, Local] static string Label(bool on) => on.ToString();
    [Dev] void OnGUI() => gun.GiveAmmo(10);
#if UNITY_EDITOR || DEVELOPMENT_BUILD
    void Update() => gun.GiveAmmo(1);
#endif
}
