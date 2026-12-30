using PurrNet.Cheetah;

// Nothing but what others read and call of it gives an entity with one of these six a Transform: this one's, the egg
// beside it reads
public class Nest : SimulatedIdentity
{
    public float Room => transform.localScale.x * 0.5f;
}
