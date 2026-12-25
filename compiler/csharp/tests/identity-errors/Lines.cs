using PurrNet.Cheetah;
using UnityEngine;

// Unity's math where the simulation refuses it: each line says what to write. What lowers is in ../identity-math.
public class Lines : SimulatedIdentity
{
    public float far, speed;
    public Vector3 at, velocity;
    public Quaternion rotation;

    // Infinity is the largest float here: compared with, and never worked on, where it would be a number
    [Simulate]
    void Past() => far = Mathf.Infinity - 1f; // expect: PCS0200

    [Simulate]
    void More() => far = speed + Mathf.Infinity; // expect: PCS0200

    [Simulate]
    void Scaled() => far = speed * float.PositiveInfinity; // expect: PCS0200

    [Simulate]
    void Wrapped() => far = speed % Mathf.Infinity; // expect: PCS0200

    [Simulate]
    void Signed() => far = -Mathf.Infinity * 2f; // expect: PCS0200

    [Simulate]
    void Halved() => far = (float.NegativeInfinity) / 2f; // expect: PCS0200

    [Simulate]
    void Added() => far += Mathf.NegativeInfinity; // expect: PCS0200

    // A vector of infinities, and what is no number, have no largest to be
    [Simulate]
    void Wide() => at = Vector3.positiveInfinity; // expect: PCS0200

    [Simulate]
    void Nothing() => far = float.NaN; // expect: PCS0200

    // A rotation's angles are set whole
    [Simulate]
    void Turns() => rotation.eulerAngles += velocity; // expect: PCS0200

    // SmoothDamp takes its arguments in their order
    [Simulate]
    void Named() => far = Mathf.SmoothDamp(far, 1f, ref speed, smoothTime: 0.3f); // expect: PCS0200

    // The match's rolls are seeded by the match
    [Simulate]
    void Seeds() => UnityEngine.Random.InitState(7); // expect: PCS0200
}
