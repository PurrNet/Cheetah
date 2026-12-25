using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages marked [On<T>, Local], in a class written in parts: this machine's code, which Unity's own message
// already is. Each loses its marks, on a line of their own or not, and the event it takes (Unity hands its message none)
public partial class LocalMoments : SimulatedIdentity
{
    public int hp;
    [Local] public int shown;

    [On<Events.Enabled>, Local]
    void OnEnable() { shown += 1; }

    [On<Events.Spawned>, Local] void Start(Events.Spawned e) { shown = 0; }

    [On<Events.Disabled>]
    [Local]
    void OnDisable() { shown -= 1; }
}
