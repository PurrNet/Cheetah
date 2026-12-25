using PurrNet.Cheetah;

// What is above it, asked: the World answers from the entities' parents, which is nothing of a Transform
public class Rooted : SimulatedIdentity
{
    public Walker other;
    public bool held, top, under;

    [Simulate]
    void Ask()
    {
        held = transform.parent != null;
        top = transform.root == transform;
        under = transform.IsChildOf(other.transform);
    }
}
