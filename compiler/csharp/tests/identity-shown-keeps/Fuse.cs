// Views in an `async` method: one before the wait and one after it, each sent when the task passes it. A task keeps
// what it needs across the wait in its frame, and a count for each View it sends is kept there too.
using PurrNet.Cheetah;
using UnityEngine;

public partial class Fuse : SimulatedIdentity
{
    public int burns;
    public float length = 3;
    public ParticleSystem sparks;
    public AudioSource hiss;

    [On<Lit>]
    async PurrTask OnLit(Lit lit)
    {
        burns += 1;
        View(() =>
        {
            sparks.Play();
            hiss.Play();
        });
        await Wait.Seconds(0.4f);
        length -= 0.5f;
        View(() => hiss.pitch = length);
        if (length <= 0)
            Destroy(gameObject);
    }
}
