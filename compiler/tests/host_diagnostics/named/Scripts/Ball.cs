using PurrNet.Cheetah;
public partial class Ball : SimulatedIdentity3D
{
    public int x;
    public float speed;
    [Simulate] void Tick() { if (x < 0) Reset(); speed = Slow(speed); }
    void Reset() => Entity.Snap();
    float Slow(float speed) { speed = speed * 0.5f; return speed; }
}
