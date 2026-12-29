// The name a test gives what it tested (`last is Truck truck`) is that one, whatever `last` is by the time the name is
// used. Run: compiler/tests/e2e/identity_tested_names_test.c ticks the Purr this lowers to. Each Yard has two Trucks of
// its own and plays one form, once: every form makes `last` the second Truck after the test, and then loads the one it
// tested, the first, with the form's number. Those that give the name another Truck load that, the second.

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Held
{
    public Unit unit;

    public void Take(Unit other) => unit = other;
}

public class Yard : SimulatedIdentity
{
    public const int Forms = 24;

    public Unit last, spare;
    public Truck first, second; // The same two, which nothing changes
    public List<Unit> all = new List<Unit>();
    public int form, at, asked, ticks;

    [Simulate]
    void Play()
    {
        if (++ticks != 3) return;
        all.Add(first);
        all.Add(second);
        switch (form)
        {
            case 1: Field(); break;
            case 2: Local(); break;
            case 3: Called(); break;
            case 4: Left(); break;
            case 5: Later(); break;
            case 6: Otherwise(); break;
            case 7: Loop(); break;
            case 8: Steps(); break;
            case 9: Element(); break;
            case 10: Works(); break;
            case 11: Tried(); break;
            case 12: TriedFirst(); break;
            case 13: Whichever(); break;
            case 14: Paid(); break;
            case 15: PaidLater(); break;
            case 16: Within(); break;
            case 17: Answers(); break;
            case 18: Again(); break;
            case 19: Set(); break;
            case 20: SetInLoop(); break;
            case 21: PaidSet(); break;
            case 22: Hauls(); break;
            case 23: Before(); break;
            case 24: Held(); break;
        }
    }

    void Swap() => last = spare;

    Unit Asks()
    {
        asked++;
        return last;
    }

    bool Swaps(Unit unit)
    {
        last = spare;
        return unit != null;
    }

    void Field()
    {
        if (last is Truck truck)
        {
            last = spare;
            truck.load = form;
        }
    }

    void Local()
    {
        var other = last;
        if (other is Truck truck)
        {
            other = spare;
            truck.load = form;
        }
        if (other != spare) at = -1;
    }

    void Called()
    {
        if (last is Truck truck)
        {
            Swap();
            truck.load = form;
        }
    }

    void Left()
    {
        if (last is not Truck truck) return;
        last = spare;
        truck.load = form;
    }

    void Later()
    {
        if (form > 3 && last is Truck truck)
        {
            last = spare;
            truck.load = form;
        }
    }

    void Otherwise()
    {
        if (form < 3) at = -1;
        else if (last is Truck truck)
        {
            last = spare;
            truck.load = form;
        }
    }

    // The first Truck, whose next is nothing
    void Loop()
    {
        while (last is Truck truck)
        {
            last = truck.next;
            truck.load += form;
        }
    }

    // `at` steps once, however often the name is used
    void Steps()
    {
        if (all[at++] is Truck truck)
        {
            truck.load = form - 1;
            truck.load += at;
        }
    }

    void Element()
    {
        if (all[at] is Truck truck)
        {
            at++;
            truck.load = form;
        }
    }

    // What a call works out is asked for once
    void Works()
    {
        if (Asks() is Truck truck)
        {
            last = spare;
            truck.load = form - 1;
            truck.load += asked;
        }
    }

    void Tried()
    {
        if (last.TryGetComponent(out Truck truck))
        {
            last = spare;
            truck.load = form;
        }
    }

    void TriedFirst()
    {
        last.TryGetComponent(out Truck truck);
        last = spare;
        if (truck != null) truck.load = form;
    }

    void Whichever()
    {
        if (last is { } unit)
        {
            last = spare;
            unit.health = form;
            if (unit == first) first.load = unit.health; // expect: PCS0938
        }
    }

    void Paid()
    {
        if (last is IPaid paid)
        {
            Swap();
            paid.Pay(form);
        }
    }

    void PaidLater()
    {
        if (form > 3 && last is IPaid paid)
        {
            last = spare;
            paid.Pay(form);
        }
    }

    // A function inside the method, called after the change
    void Within()
    {
        if (last is Truck truck)
        {
            void Loads() { truck.load = 16; }
            last = spare;
            Loads();
        }
    }

    bool Ready() => last is Truck truck && Swaps(truck) && truck == first;

    void Answers()
    {
        if (Ready()) first.load = form;
    }

    // Two tests that give one name each, side by side
    void Again()
    {
        if (form > 3)
        {
            if (last is Truck truck)
            {
                last = spare;
                truck.load = form - 1;
            }
        }
        last = first;
        if (form > 4)
        {
            if (last is Truck truck)
            {
                last = spare;
                truck.load += 1;
            }
        }
    }

    void Set()
    {
        if (last is Truck truck)
        {
            truck = second;
            truck.load = form; // expect: PCS0938
        }
    }

    void SetInLoop()
    {
        while (last is Truck truck)
        {
            if (at == 0) truck = second;
            truck.load += form; // expect: PCS0938
            last = null;
            at++;
        }
    }

    void PaidSet()
    {
        if (form > 3 && last is IPaid paid)
        {
            paid = spare as IPaid;
            if (paid != null) paid.Pay(form);
        }
    }

    void Hauls()
    {
        second.next = first; // expect: PCS0938
        second.hauls = form;
    }

    // One tested as the tick started, when it had its load, is read as it was then
    void Before()
    {
        first.load = 0; // expect: PCS0938
        if (last.Previous() is Truck truck)
        {
            last = spare;
            first.load = truck.load;
        }
    }

    // One that a struct has, which a method of the struct changes
    void Held()
    {
        var held = new Held { unit = last };
        if (held.unit is Truck truck)
        {
            held.Take(spare);
            truck.load = form;
        }
        if (held.unit != spare) at = -1;
    }
}
