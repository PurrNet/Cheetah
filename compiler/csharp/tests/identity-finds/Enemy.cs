using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public int health = 10;
    public Vector3 at;

    public bool IsDead() => health <= 0;
    public void Hit(int damage) => health -= damage;
}
