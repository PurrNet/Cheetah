using PurrNet.Cheetah;
using UnityEngine;

// Warms the room each frame; the camera it holds shows the room.
public partial class Thermostat : SimulatedIdentity
{
    public Camera view;
    public float temperature = 18f;

    [Simulate]
    void OnTick()
    {
        temperature += 0.5f * Match.deltaTime;
        View(() => view.fieldOfView = 50f + temperature);
    }
}
