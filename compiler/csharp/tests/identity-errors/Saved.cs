// What PlayerPrefs answers, set on a line the simulation runs: what this machine saved, which the words say to keep in
// the field marked [Local] and set in an OnEnable with no mark, naming the field's line and the line to move; the same
// under a test of it, and of a field marked [Local] already. Set as the words say, it lowers (`kept`).
using PurrNet.Cheetah;
using UnityEngine;

public class Saved : SimulatedIdentity
{
    public int best;
    public float volume;
    [Local] public int shown;
    [Local] public int kept;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        best = PlayerPrefs.GetInt("Best", 0); // expect: PCS0542
        shown = PlayerPrefs.GetInt("Shown", 0); // expect: PCS0542
    }

    void OnEnable()
    {
        kept = PlayerPrefs.GetInt("Kept", 0);
    }

    [Simulate]
    void Tick()
    {
        if (PlayerPrefs.GetFloat("Volume") > 0.5f) volume = 1f; // expect: PCS0542
    }
}
