// The floor: what lands on it counts itself here, through a Collision2D's `gameObject`.

using PurrNet.Cheetah;

public class Floor : SimulatedIdentity
{
    public int landed;
}
