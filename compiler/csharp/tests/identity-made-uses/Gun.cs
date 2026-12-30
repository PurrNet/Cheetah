using System;
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public interface ILoaded
{
    int Rounds { get; }
    void Load(int rounds);
}

public partial class Gun : SimulatedIdentity, ILoaded
{
    public int ammo = 10;
    public Barrel barrel; // A child's script, set in the prefab
    public Transform muzzle;
    public GameObject shellPrefab;
    public Maker owner;
    public int woke;
    public int reloaded;
    public int spare;
    public event Action<int> Fired;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => woke = ammo;

    public int Rounds => ammo;
    public int Pairs { get => ammo / 2; set => ammo = value * 2; }
    public void Arm(int to) => ammo = to;
    public void Load(int rounds) => ammo += rounds;

    // Changes its own, gives a value, and tells who listens
    public int Fire(int shots)
    {
        ammo -= shots;
        barrel.Heat(shots); // expect: PCS0938
        Fired?.Invoke(shots); // expect: PCS0920 PCS0936
        return ammo;
    }

    // Reads its place, a child's, its body and who made it
    public Vector3 Muzzle() => muzzle.position; // expect: PCS0938
    public float Drop() => transform.position.y - owner.floor; // expect: PCS0938
    public void Kick(Vector3 by)
    {
        var body = GetComponent<PurrRigidbody>();
        body.linearVelocity += by;
        owner.kicked += 1; // expect: PCS0938
    }

    // Spawns another, under itself
    public GameObject Eject() => Instantiate(shellPrefab, transform);

    public void Scrap() => Destroy(gameObject);

    public void Reload() => StartCoroutine(Reloading()); // expect: PCS0915
    IEnumerator Reloading()
    {
        yield return null;
        reloaded = ammo;
    }
}
