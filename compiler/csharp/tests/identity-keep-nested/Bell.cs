using PurrNet.Cheetah;
using UnityEngine;

// No static at all, in another of the messages Unity runs as an object is made: a handler of its own (`Bell_Keeps`).
// `false`: the bell's place in the world is not kept, as Unity has it. What asks whether the game plays is so in a match
public class Bell : SimulatedIdentity
{
    public int rung;

    void OnEnable()
    {
        if (!Application.isPlaying) return;
        this.transform.SetParent(null, false);
        if (Application.isPlaying) DontDestroyOnLoad(this.gameObject);
    }

    [Simulate] void Tick() => rung++;
}
