using PurrNet.Cheetah;
using UnityEngine;

// `DontDestroyOnLoad(gameObject)` in plain C# that the match can't follow: it would keep this machine's GameObject, and the
// entity it shows would go with its scene (../identity-keep-nested has the lines it follows)
public class Stays : SimulatedIdentity
{
    public bool persists;
    public int held;

    // Only this machine knows whether the line runs
    void Awake()
    {
        if (persists) DontDestroyOnLoad(gameObject); // expect: PCS0532
    }

    // ...as here, past a way out
    void Start()
    {
        if (!persists) return;
        DontDestroyOnLoad(gameObject); // expect: PCS0532
    }

    // A message of every frame
    void Update()
    {
        if (held > 3) DontDestroyOnLoad(gameObject); // expect: PCS0532
    }

    // In a helper, said where the engine's code calls it
    public void Hold() => DontDestroyOnLoad(gameObject);
    void OnMouseDown() => Hold(); // expect: PCS0506

    // Of the simulation's own, where a condition is the match's
    [Simulate]
    void Tick()
    {
        held++;
        if (persists && held == 4) DontDestroyOnLoad(gameObject);
    }
}

// The condition beside `Instance = this;`, which the match does run
public class StaysOne : SimulatedIdentity // expect: PCS0526
{
    public static StaysOne Instance;
    public bool persists;
    public int held;

    void Awake()
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        if (persists) DontDestroyOnLoad(gameObject); // expect: PCS0532
    }

    [Simulate] void Tick() => held++;
}
