using Godot;
using PurrNet.Cheetah;

public partial class Puppet : SimulatedIdentity2D
{
    [Simulate]
    void Reach(PurrAnimator anim)
    {
        anim.SetFloat("Speed", 1f);
        anim.SetIKPosition("Hand", Vector3.Zero); // expect: PCS0533
        anim.SetLookAtHead("Head"); // expect: PCS0533
    }
}
