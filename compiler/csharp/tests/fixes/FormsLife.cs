using PurrNet.Cheetah;
using UnityEngine;

// The six of Unity's names marked, in a class whose object turns itself off: each written in its form, `OnEnable`'s
// and `OnDisable`'s the [On<T>] methods of `Enabled` and `Disabled`
public class FormsLife : SimulatedIdentity
{
    public int woken, on, started, off, gone;
    public float age;

    [On<Events.EarlySpawned>]
    void Awake() { woken += 1; }

    [On<Events.Enabled>]
    void OnEnable() { on += 1; }

    [On<Events.Spawned>]
    void Start() { started += 1; }

    [Simulate]
    void Update()
    {
        age += Time.deltaTime;
        if (age > 3)
            gameObject.SetActive(false);
    }

    [On<Events.Disabled>]
    void OnDisable() { off += 1; }

    [On<Events.Destroyed>]
    void OnDestroy() { gone += 1; }
}
