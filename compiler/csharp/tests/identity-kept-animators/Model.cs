// The model's own class: it reaches its animator as its own, and its root's reference to it.

using PurrNet.Cheetah;

public class Model : SimulatedIdentity
{
    public Hero hero;
    public float seen;
    PurrAnimator anim;

    void Awake() => anim = GetComponent<PurrAnimator>();

    [Simulate] void Read() => seen = anim.GetFloat("Speed");

    [Simulate] void Back() { if (hero != null && hero.model != null) hero.model.SetFloat("Back", 3); }
}
