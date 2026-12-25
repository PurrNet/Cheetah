using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public class Moving : SimulatedIdentity
{
    // system Moving_Move(mut Body body, Demo demo, Time time, with Moving, without Frozen): the class is one filter,
    // the test at the top the other. Only the first row passes both. The test of `demo` is no filter: it stays code.
    [Simulate]
    void Move(Body body, in Demo demo)
    {
        if (HasComponent<Frozen>()) return;
        if (!demo.running) return;
        body.position.x += body.speed * Match.deltaTime;
        if (body.position.x > 2)
        {
            body.position.x -= 4;
            entity.Snap(); // Wrap immediately instead of interpolating across the lane.
        }
    }
}
