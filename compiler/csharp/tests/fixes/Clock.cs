using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's Time.* in simulated code (PCS0588), rewritten to Match.* by its quick fix; plain [View] and plain
// MonoBehaviour keep Unity's Time.* untouched.
public class Clock : SimulatedIdentity
{
    public float age;
    public float now;
    public int ticks;
    [Local] public float shown;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Time.timeScale = 0;

    [Simulate]
    void Step()
    {
        age += Time.deltaTime;
        now = UnityEngine.Time.time;
        ticks = Time.frameCount;
    }

    [View]
    void Show() => shown += Time.deltaTime;
}

public class PlainClock : MonoBehaviour
{
    public float shown;

    void Update() => shown += Time.deltaTime;
}
