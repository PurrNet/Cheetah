using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// What a seeker names. It counts its ticks, stands where its hp and its age say, and one that is mortal leaves the
// match at the end of its third tick: from the fourth, a reference to it names nothing.
public class Health : SimulatedIdentity
{
    public int hp = 5;
    public int age;
    public bool mortal;
    public Health next;
    public int poked;

    public bool IsDead => hp <= 0;

    public void Hurt(int by) => hp -= by;

    public void Poke(int by) => poked += by;

    // (Changes nothing of its own: what calls it through a reference is no Edit)
    public void Breed() => Spawn(new Token());

    public int Peek(int more) => hp + more;

    [Simulate]
    void Tick()
    {
        age += 1;
        transform.localPosition = new Vector3(hp, age, 0f);
        if (mortal && age == 3) Destroy(gameObject);
    }
}
