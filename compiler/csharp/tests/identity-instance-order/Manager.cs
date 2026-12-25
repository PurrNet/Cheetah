using PurrNet.Cheetah;
using UnityEngine;

// The singleton as Unity scripts have it, `Instance = this;` in `Awake` behind the guard, with [On<T>] methods of the
// object's making beside it. Unity runs `Awake` first of an object's moments: its [On<T>] methods of `EarlySpawned` and
// `Enabled` find `Instance` set to it (`Manager_KeepsInstance` runs before them), and the second manager, which the
// guard destroys, finds the first.
public class Manager : SimulatedIdentity
{
    public static Manager Instance;

    public int members;
    public int wokeAsOne;
    public int enabledAsOne;

    void Awake()
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
    }

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        if (Instance == this) wokeAsOne = 1;
    }

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e)
    {
        if (Instance == this) enabledAsOne = 1;
    }

    public void Join() => members += 1;
}
