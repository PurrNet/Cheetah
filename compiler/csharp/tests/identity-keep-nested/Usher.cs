using PurrNet.Cheetah;
using UnityEngine;

// The guard that destroys nothing: only the first made is kept, and a second one goes with its scene. Nothing of the
// simulation's reads `First`: the match has it for the keep alone
public class Usher : SimulatedIdentity
{
    public static Usher First;
    public int score;

    void Awake()
    {
        if (First == null)
        {
            First = this;
            gameObject.transform.parent = null;
            DontDestroyOnLoad(gameObject);
        }
    }

    [Simulate] void Tick() => score++;
}
