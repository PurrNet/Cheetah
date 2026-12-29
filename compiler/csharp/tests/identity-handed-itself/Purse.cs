using System;
using PurrNet.Cheetah;

public struct Armor : IComponent { public int left; }

// A struct component is a copy where it is taken, and code kept in a local is handed an object's own component
public class Purse : SimulatedIdentity
{
    public int coins = 7;
    public int copied, tested, worn, fresh, asked;
    public bool done;

    void Wear()
    {
        if (TryGetComponent(out Armor armor)) // expect: PCS0901
            armor.left -= 5;
    }

    [Simulate]
    void Copied()
    {
        if (done)
            return;
        var armor = GetComponent<Armor>();
        Wear();
        copied = armor.left;
        fresh = GetComponent<Armor>().left;
    }

    // One the test at the top gives is one too, where the method doesn't write through it
    [Simulate, After(nameof(Copied))]
    void Tested()
    {
        if (!TryGetComponent(out Armor armor))
            return;
        if (done)
            return;
        Wear();
        tested = armor.left;
    }

    // Where it does, it is the object's own
    [Simulate, After(nameof(Tested))]
    void Worn()
    {
        if (!TryGetComponent(out Armor armor))
            return;
        if (done)
            return;
        armor.left--;
        Wear();
        worn = armor.left;
    }

    int Count(Purse from)
    {
        coins++;
        return from.coins;
    }

    [Simulate, After(nameof(Worn))]
    void Asked()
    {
        if (done)
            return;
        done = true;
        Func<Purse, int> count = Count;
        asked = count(GetComponent<Purse>()); // expect: PCS0936
    }
}
