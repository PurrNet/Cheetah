// What a simulated class's code refuses of C#'s own forms besides Refused.cs: what names its own fields, another
// entity's, or the entity's own Transform.

using PurrNet.Cheetah;
using UnityEngine;

public class Health : SimulatedIdentity
{
    public int hp = 10;
    public Health target;
    public int[] slots = new int[3];

    static System.IDisposable Held() => null;
    static void Drop(Health its) => its.tag = "Dead";

    [Simulate]
    void Tick()
    {
        ref int slot = ref slots[0]; // expect: PCS0201
        ref int theirs = ref target.hp; // expect: PCS0201
        slot += theirs;
        int Hp() { int One() => 1; return hp + One(); } // expect: PCS0112
        hp = Hp();
        Health other = target;
        int Peek() { int None() => 0; return other.hp + None(); } // expect: PCS0112
        hp += Peek();
        void Take(Health its) { Drop(its); } // expect: PCS0112
        Take(target);
        void Hand(Health its) { var one = its; Drop(one); } // expect: PCS0112
        Hand(target);
        // (Read as a method of the class, and said of where it is written)
        void Guarded(int by)
        {
            hp += by;
            lock (slots) { hp++; } // expect: PCS0114
        }
        Guarded(2);
        switch (hp)
        {
            case 1:
                hp++;
                goto case 2;
            case 2:
                using (Held()) { hp--; } // expect: PCS0113
                break;
        }
        Transform t = transform, u = transform; // expect: PCS0101
    }
}
