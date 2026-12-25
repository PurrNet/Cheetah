// Kicks its Ball on its first tick (2 at once: 1 meter a second up from the step after), and each tick reads how fast
// the ball rises, by the ball's own Rising, before the step: 0 on the first tick, 1 from the second on.

using PurrNet.Cheetah;

public class Kicker : SimulatedIdentity
{
    public Ball ball;
    public int ticks;
    public float rising;

    [Simulate]
    void Play()
    {
        ticks += 1;
        if (ticks == 1)
            ball.Kick(2); // expect: PCS0938
        rising = ball.Rising(); // expect: PCS0902
    }
}
