using PurrNet.Cheetah;
using UnityEngine;

// What a seeker names: its hp, the next it names in turn, and its methods.
public class Health : SimulatedIdentity
{
    public int hp = 5;
    public Health next;

    public bool IsDead => hp <= 0;

    public void Hurt(int by) => hp -= by;

    public int Take(int by)
    {
        hp -= by;
        return hp;
    }

    public int Peek(int more) => hp + more;
}
