// ScriptableObjects that extend one another: one data type of the root's name, whose rows each say which class they are of

using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public abstract class Weapon : ScriptableObject
{
    public int damage = 3;
    [SerializeField] Weapon next;

    public Weapon Next => next;
    public abstract int Cost { get; }
    public abstract int Hit(int level);
    public virtual float Reach() => 1f;
    public virtual string Label => "a " + name;
    public int Twice(int level) => Hit(level) * 2;
    public virtual void Land(Fighter on, int times) => on.hurt += damage * times;
}
