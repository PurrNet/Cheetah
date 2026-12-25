using PurrNet.Cheetah;
using UnityEngine;

// A statement that reads one thing of another entity more than once reads it once, into a local before it: each read
// through a reference is a lookup of its own in what purrc generates, and a rotation goes up the parents.
public class Reader : SimulatedIdentity
{
    public Mark target;
    public Vector3 at;
    public float far;
    public bool near;

    [Simulate]
    void Twice()
    {
        far = target.transform.position.x + target.transform.position.y; // expect: PCS0938
        // The place and the matrix of one entity are one read of its matrix
        at = target.transform.position + target.transform.TransformPoint(at);
        // A declaration, and a test whose first read is sure to run
        var sum = target.transform.forward + target.transform.up;
        if (target.transform.position.y > 0 && target.transform.position.x > 0) at = sum;
        // After a test on one line, a block holds the read
        if (near) at = target.transform.right + target.transform.up;
    }

    // The entity's own place changed between two reads of another's, which may be under it: read again (no hint)
    [Simulate]
    void Carried()
    {
        var was = target.transform.position; // expect: PCS0938
        transform.localPosition += Vector3.up;
        at = was + target.transform.position;
    }

    // What is returned
    [Simulate]
    void Returned() => at = Spread();

    Vector3 Spread() => target.transform.forward * far + target.transform.forward; // expect: PCS0938

    // Reads that may not run stay where they are: both are behind the test
    [Simulate]
    void Maybe()
    {
        at = near ? target.transform.forward + target.transform.up : Vector3.zero; // expect: PCS0938
    }

    // A call of the game's that changes its own sits between the reads: each is read where it is written
    [Simulate]
    void Between()
    {
        at = target.transform.forward + Step() + target.transform.forward; // expect: PCS0938
    }

    Vector3 Step()
    {
        far += 1;
        return at;
    }

    // One that only reads does not come between them
    [Simulate]
    void Among()
    {
        at = target.transform.forward + Scaled() + target.transform.forward; // expect: PCS0938
    }

    Vector3 Scaled() => at * far;
}
