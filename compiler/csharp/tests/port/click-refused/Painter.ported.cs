using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// One painter for the whole match: a click paints where the camera stands, for a coin: the camera is no command's to read
public class Painter : SimulatedIdentity
{
    public static Painter Current;
    public Camera view;
    public Vector3 painted;
    public int strokes;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Current = this;
    }

    [Simulate]
    void OnTick()
    {
        if (Input.GetMouseButtonDown(0))
            Paint();
    }

    void Paint()
    {
        strokes++;
        Purse.Coins -= 1;
        painted = view.transform.position;
    }
}
