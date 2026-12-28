// The size of another object's CharacterController set from sizes: from its own, inside a call (`Mathf.Max(height,
// body.radius * 2f)`), which is read as the lines before it left it; and from that of a second name of the same object,
// which may be another's, read where its line stands: after the line above it. The second walker's, half a meter wide
// and two tall.
//
// - Tick 30: it would be half a meter tall, but is as tall as it is wide, 1, its center a quarter up.
// - Tick 32: 1.5 tall, its center as far up as that, by the other name.
// - Tick 34: 1.25 tall, a fifth of that wide, 0.25, by a `?.` of the other name.
// - Tick 36: over 1 tall, so a quarter of a meter less, 1, and its width kept under half of that.

using PurrNet.Cheetah;
using UnityEngine;

public class Fitter : SimulatedIdentity
{
    public PurrCharacterController body, same;

    [Simulate]
    void Fit()
    {
        if (body == null || same == null) return;
        if (Match.tick == 30) SetHeight(0.5f);
        if (Match.tick == 32)
        {
            body.height = 1.5f;
            body.center = Vector3.up * same.height; // expect: PCS0902
        }
        if (Match.tick == 34)
        {
            body.height = 1.25f;
            body.radius = same?.height * 0.2f ?? 0; // expect: PCS0902
        }
        if (Match.tick == 36 && body.height > 1)
        {
            body.height = Mathf.Max(body.height - 0.25f, 0.5f);
            body.radius = Mathf.Min(body.radius, body.height * 0.5f);
        }
    }

    private void SetHeight(float height)
    {
        var center = body.center; // expect: PCS0902
        center.y = height * 0.5f;
        body.height = Mathf.Max(height, body.radius * 2f);
        body.center = center;
    }
}
