// A class under one with [ViewCall]s. An override of one: the mark is the base method's, and a call plays the
// object's own. And lines of its own beside the ones it inherits: an object of it plays both.
using UnityEngine;
using PurrNet.Cheetah;

public partial class Paladin : Knight
{
    public ParticleSystem halo;

    protected override void Glow() => halo.Play();

    protected override void Rally(int men = 3) => animator.SetInteger("Rally", men * 2);

    [ViewCall] void Shine(int much) => animator.SetInteger("Shine", much);

    [On<Damage>] void Blessed(Damage d)
    {
        Shine(d.amount);
        Rally();
        View(() => halo.Stop());
    }
}
