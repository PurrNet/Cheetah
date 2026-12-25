// A push over the step in a game whose code sets the match's time scale, in 2D (identity-time-scale-push has the 3D):
// AddForce and AddForceAtPosition with ForceMode2D.Force give a tick's worth of it, by the tick's own length
// (`time.dt`), which the scale doesn't change. The Update that pushes is handed the tick's Time beside the match's clock.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Pusher : SimulatedIdentity
{
    public Vector2 wind;
    public float scale;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1;

    [Simulate] public void OnTick()
    {
        scale = Match.timeScale;
        var body = GetComponent<PurrRigidbody2D>();
        body.AddForce(wind);
        body.AddForceAtPosition(wind, (Vector2)transform.position + Vector2.up);
    }
}
