using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public class Body : SimulatedIdentity
{
    public float2 position;
    public float speed = 1;
    [Local] public float2 seenAt; // Where a view saw it, blended between ticks
    [Local] public Lane lane;

    // view Body_Active(mut Body body, with Moving, without Frozen): both tests in one condition
    [View]
    void Active()
    {
        if (!HasComponent<Moving>() || HasComponent<Frozen>()) return;
        seenAt = position;
        lane = Lane.Active;
    }

    // The twin's own spelling still works on a method
    [View, With<Moving>, With<Frozen>]
    void Blocked()
    {
        seenAt = position;
        lane = Lane.Blocked;
    }

    // view Body_Excluded(mut Body body, without Moving): Unity's test, for a component nothing is read of
    [View]
    void Excluded()
    {
        if (GetComponent<Moving>() != null) return;
        seenAt = position;
        lane = Lane.Excluded;
    }
}

public static partial class Systems
{
    [View, Native]
    static void Labels(in Demo demo, ref Panel panel)
    {
        panel.button = demo.running ? "Pause the match" : "Resume the match";
        if (panel.pressed)
        {
            panel.pressed = false;
            PurrCommands.SetRunning(!demo.running);
        }
    }
}
