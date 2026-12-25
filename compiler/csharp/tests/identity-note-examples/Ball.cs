using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Ball : SimulatedIdentity             // no fields: being on the entity is the state
{
    // system (Transform transform, mut Body body, with Ball)
    [Simulate]
    void Bounce()
    {
        var body = GetComponent<Body>();          // needed: a Ball with no Body is an error where it is made
        var at = transform.localPosition;
        if (Mathf.Abs(at.x) > 160) body.velocity.x = -body.velocity.x;
        if (Mathf.Abs(at.y) > 160) body.velocity.y = -body.velocity.y;
    }
}
