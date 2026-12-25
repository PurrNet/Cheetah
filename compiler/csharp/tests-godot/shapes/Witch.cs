using Godot;
using PurrNet.Cheetah;

// Another's mask, of a character known by its class and by no more than its base
public partial class Witch : SimulatedIdentity
{
    [Export] public Hero Cursed;
    [Export] public CollisionObject3D Any;

    [Simulate]
    void Curse()
    {
        if (Cursed != null) Cursed.CollisionMask = 0;
        if (Any != null) Any.SetCollisionMaskValue(3, true);
    }
}
