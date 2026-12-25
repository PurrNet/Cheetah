using PurrNet.Cheetah;
using UnityEngine;

// The script chosen: a score that starts at one.
public class Score : SimulatedIdentity
{
    public int points;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        points = 1;
    }
}
