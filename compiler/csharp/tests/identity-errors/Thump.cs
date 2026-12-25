using PurrNet.Cheetah;

// A touch heard on this machine as plain C# ([On<T>, Local] of an instance) can't read what only the step that found it
// had: the physics has gone on by the frame
public class Thump : SimulatedIdentity
{
    [Local] public float loudness;

    [On<Events.Touched>, Local]
    void OnTouchedLocal(Events.Touched t) => loudness = t.relativeVelocity.magnitude; // expect: PCS0533
}
