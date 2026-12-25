using PurrNet.Cheetah;
using UnityEngine;

// A line that reaches Unity's objects is wrapped in a View (PCS0548), which then reads a value the simulation keeps
// otherwise (PCS0544): a Transform's place, which the simulation keeps as the entity it is of, and a property with
// code. Played, the View would read them later; the fix works each out on the line before the View, where the code
// read it, and hands the View that.
public partial class Beam : SimulatedIdentity
{
    public Transform muzzle;
    public AudioClip hum;
    public Animator animator;
    public float reach;

    public float Width => reach * 0.1f;

    [Simulate]
    void Step()
    {
        reach = muzzle.position.y + 1f;
        var muzzlePosition = muzzle.position;
        View(() => AudioSource.PlayClipAtPoint(hum, muzzlePosition));
        var width = Width;
        View(() => animator.SetFloat("Width", width));
    }
}
