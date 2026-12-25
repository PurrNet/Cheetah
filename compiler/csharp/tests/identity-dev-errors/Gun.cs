// Code every build has, using what only a development build has: said in the editor, not when the release is built.
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

[Dev] public struct Cheated : IEvent { public int amount; }
[Dev] public static class Cheats { public static int Most() => 30; }

public class Gun : SimulatedIdentity
{
    public int ammo;
    public GunRange range; // expect: PCS0599
    [Dev] void Refill() => ammo = 30;
    [Dev, Command] public void GiveAmmo(int amount, [Sender] PlayerID sender = default) => ammo += amount;

    [Simulate] void Tick() { if (ammo == 0) Refill(); } // expect: PCS0599
    [On<Cheated>] void OnCheated(Cheated cheated) => ammo = cheated.amount; // expect: PCS0599
    [View] void Show() => Debug.Log(Cheats.Most()); // expect: PCS0599
    [Dev, Simulate] void Fine() { Refill(); Debug.Log(nameof(GunRange)); }
    [Dev, Command, Local] void SetHud(float value) { }
    [Dev, Simulate] void CrossBoundary() => SetHud(10); // expect: PCS0106
    [Command, Local] void MissingDev() { } // expect: PCS0009
    [Dev, Command, Local, WithOwnership] void OwnedLocal() { } // expect: PCS0009
    [Dev, Command, Local] void ObjectArgument(GameObject obj) { } // expect: PCS0009
    [Dev, Command, Local] void TryWrite() => ammo = 1; // expect: PCS0506
    [View] void Named() => Debug.Log(nameof(Refill)); // A name alone is text
}

public class Hud : MonoBehaviour
{
    public Gun gun;
    void OnGUI() => gun.GiveAmmo(10); // expect: PCS0599
    [Dev] void Update() => gun.GiveAmmo(10);
#if UNITY_EDITOR
    void Awake() => gun.GiveAmmo(10);
#else
    void Start() => gun.GiveAmmo(10); // expect: PCS0599
#endif
}
