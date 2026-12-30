using PurrNet.Cheetah;
using UnityEngine;

// The same in `Awake`, which Unity runs, beside `Instance = this;`: the handler written for the static does it too
// (`Warden_KeepsInstance`), with the usual guard
public class Warden : SimulatedIdentity
{
    public static Warden Instance { get; private set; }
    public int score;

    void Awake()
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        transform.SetParent(null);
        DontDestroyOnLoad(gameObject);
    }

    [Simulate] void Tick() => score++;
}
