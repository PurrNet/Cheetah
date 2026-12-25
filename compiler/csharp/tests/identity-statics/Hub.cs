using PurrNet.Cheetah;
using UnityEngine;

// The singleton as Unity scripts have it: `Instance = this;` in `Awake`, behind the usual guard. `Awake` is Unity's
// message and stays plain C#, which Unity runs on each machine, so plain C# reads the `Instance` it sets (Hud.cs).
// For the simulation the lowering writes what the lines mean, a method every Hub hears as it is made
// (`Hub_KeepsInstance`): the first made is the one, and one made while it lives destroys itself.
public class Hub : SimulatedIdentity
{
    public static Hub Instance;

    public int mark;
    public bool quits;

    [Simulate]
    void Leave()
    {
        if (quits) Destroy(gameObject);
    }

    void Awake()
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        DontDestroyOnLoad(gameObject);
    }

    void OnDestroy()
    {
        if (Instance == this) Instance = null;
    }
}
