using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    // system Ball_Bounce(mut Body body, with Ball): another identity of the same entity is a parameter, and Ball,
    // which the code reads nothing of, is the filter
    [Simulate]
    void Bounce(Body body)
    {
        if (Mathf.Abs(body.position.x) > 160) body.velocity.x = -body.velocity.x;
        if (Mathf.Abs(body.position.y) > 160) body.velocity.y = -body.velocity.y;
    }

    // view Ball_Show(mut Body body, with Ball): GetComponent with no test is the same binding
    [View]
    void Show()
    {
        var body = GetComponent<Body>();
        body.shown = body.position;
        body.shade = Color.red;
    }
}
