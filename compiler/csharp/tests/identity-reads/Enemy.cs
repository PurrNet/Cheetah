using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public float health = 10;
    public float armor = 2;
    public Vector3 at;
    public int level = 1;
    public Enemy next;
    public float seen;
}
