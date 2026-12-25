using PurrNet.Cheetah;
using UnityEngine;

// A coin the walker picks up as it passes: the points go to the score, another script.
public class Pickup : SimulatedIdentity
{
    public Mover walker;
    public Score score;
    public int worth = 5;

    [Simulate]
    void OnTick()
    {
        if (walker != null && walker.transform.localPosition.x >= transform.localPosition.x)
        {
            score.Add(worth);
            Destroy(gameObject);
        }
    }
}
