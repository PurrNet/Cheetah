// A push over the step in a game whose code sets the match's time scale:
// AddForce, AddForceAtPosition and AddExplosionForce with ForceMode.Force or Acceleration give a tick's
// worth of it, by the tick's own length (`time.dt`), the step's length, which the scale doesn't change. The Update that
// pushes is handed the tick's Time beside the match's clock: found by the Physics project's Blaster in Unity, whose
// Purr named a `time` its system wasn't handed.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Pusher : SimulatedIdentity
{
    public Vector3 wind;
    public float scale;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1;

    [Simulate]
    void Update()
    {
        scale = Match.timeScale;
        var body = GetComponent<PurrRigidbody>();
        body.AddForce(wind);
        body.AddForce(wind, ForceMode.Acceleration);
        body.AddForceAtPosition(wind, transform.position + Vector3.up);
        body.AddExplosionForce(10, transform.position + Vector3.left, 5);
    }

    // One that follows the fixed step: the same pushes, in the ticks the scale gives the step
    [Simulate]
    void FixedUpdate()
    {
        GetComponent<PurrRigidbody>().AddForce(wind * Match.deltaTime, ForceMode.VelocityChange);
    }
}
