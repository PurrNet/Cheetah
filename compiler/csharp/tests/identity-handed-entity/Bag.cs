using PurrNet.Cheetah;
using UnityEngine;

// What each function is handed: its methods use their own object's entity
public partial class Bag : SimulatedIdentity
{
    public int count = 10;
    public int taken, heard;
    public AudioSource sound;

    // A shown line, whose object is the entity, and a Send to its own entity
    public void Remove(int n)
    {
        count -= n;
        taken += n;
        View(() => sound.Play());
        if (count <= 0)
            entity.Send(new Emptied { by = n });
    }

    // ...its own entity destroyed
    public void Drop()
    {
        count = 0;
        Destroy(gameObject);
    }

    // ...and nothing of its entity: a function that calls only this is handed none
    public void Add(int n) => count += n;

    [On<Emptied>]
    void Heard(Emptied emptied) => heard += emptied.by;
}
