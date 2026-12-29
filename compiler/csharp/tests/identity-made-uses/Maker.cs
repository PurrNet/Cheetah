// What code asks of an object it has just spawned: its scripts' fields are what it was made with, a method of it runs at
// once, and what is under it is there with it. Its own OnEarlySpawned runs at the end of the tick, after all of that.

using PurrNet.Cheetah;
using UnityEngine;

public class Maker : SimulatedIdentity
{
    public Gun gunPrefab;
    public int ticks;
    public float floor = -5;
    public int kicked;

    public int began, left, heat, rounds, chained, once;
    public Gun gun;
    [Simulate]
    void Uses()
    {
        if (ticks != 0) return;
        var made = Instantiate(gunPrefab, new Vector3(1, 2, 3), Quaternion.identity);
        began = made.ammo;
        made.ammo += 5; // expect: PCS0906
        made.owner = this;
        left = made.Fire(2);
        heat = made.barrel.heat; // expect: PCS0938
        made.barrel.Heat(3);
        made.Load(1);
        rounds = made.Rounds;
        gun = made;
        chained = Instantiate(gunPrefab).Fire(4); // expect: PCS0906
        once = Instantiate(gunPrefab).ammo;
    }

    // Under a test that calls code, from one of its fields to another, and through a property's code
    public Gun tested;
    public int fromParts;
    [Simulate]
    void Between()
    {
        if (ticks != 0) return;
        var made = Instantiate(gunPrefab);
        if (Ready()) made.Arm(3); // expect: PCS0906
        made.spare = made.ammo;
        made.Pairs = 4;
        made.ammo -= 1;
        tested = made;
        var parts = Spawn(new Gun { ammo = 2 }, new PurrNet.Cheetah.Game.Box3D.Body()).GetComponent<Gun>();
        parts.Load(5); // expect: PCS0906
        fromParts = parts.ammo * 10 + parts.Pairs;
        Destroy(parts.gameObject);
    }

    bool Ready() => floor < 0;

    public Vector3 muzzleAt;
    public float drop;
    public Gun placed;
    public GameObject shell;
    [Simulate]
    void Places()
    {
        if (ticks != 0) return;
        placed = Instantiate(gunPrefab, new Vector3(0, 7, 0), Quaternion.identity);
        placed.owner = this;
        placed.transform.position += Vector3.right; // expect: PCS0903
        muzzleAt = placed.Muzzle();
        drop = placed.Drop();
        placed.Kick(Vector3.up);
        shell = placed.Eject();
    }

    public int heard;
    public Gun listened;
    [Simulate]
    void Listens()
    {
        if (ticks != 0) return;
        var made = Instantiate(gunPrefab);
        made.Fired += OnFired; // expect: PCS0906
        made.Fire(3);
        listened = made;
    }

    void OnFired(int shots) => heard += shots;

    public int asInterface;
    public bool isLoaded;
    public Gun reloading;
    [Simulate]
    void Others()
    {
        if (ticks != 0) return;
        var made = Instantiate(gunPrefab);
        ILoaded loaded = made;
        loaded.Load(7);
        asInterface = loaded.Rounds;
        isLoaded = made.GetComponent<Gun>() != null && made.TryGetComponent(out ILoaded _);
        made.Reload(); // expect: PCS0906
        reloading = made;
        Instantiate(gunPrefab).Scrap();
    }

    public int found;
    [Simulate]
    void Finds()
    {
        if (ticks != 0) return;
        var made = Instantiate(gunPrefab);
        found = made.GetComponentInChildren<Barrel>().heat + made.transform.childCount * 10; // expect: PCS0938
    }

    public Bullet bulletPrefab;
    public Bullet bullet;
    public int spun;
    [Simulate]
    void Launches()
    {
        if (ticks != 0) return;
        bullet = Instantiate(bulletPrefab);
        bullet.Launch(Vector3.forward);
        var hit = Instantiate(bulletPrefab);
        hit.Launch(Vector3.back);
        hit.Hit(1); // expect: PCS0906
        spun = hit.spin;
    }

    [Simulate]
    void Count() => ticks += 1;
}
