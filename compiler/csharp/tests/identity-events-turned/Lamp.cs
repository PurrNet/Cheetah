using PurrNet.Cheetah;
using UnityEngine;

// Subscribes in OnEnable and takes it off in OnDisable, as a Unity script does: while its object is off it hears nothing
public class Lamp : SimulatedIdentity
{
    public Bell bell;
    public int heard;
    public int lastTick;

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e)
    {
        bell.Rang += Count; // expect: PCS0938
    }

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e)
    {
        bell.Rang -= Count; // expect: PCS0938
    }

    void Count(int tick)
    {
        heard++;
        lastTick = tick;
    }
}
