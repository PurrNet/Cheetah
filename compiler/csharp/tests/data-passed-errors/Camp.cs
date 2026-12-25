using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp;
}

// Methods handed an element of a list that name the list, or change what the element is counted by
public class Camp : SimulatedIdentity
{
    List<Unit> units = new List<Unit>();
    List<int> order = new List<int>();
    Unit own = new Unit();
    int at;
    Func<int> pick;

    void Next(Unit unit) { at++; unit.hp = at; }

    void Turn(Unit unit) { unit.hp++; order.RemoveAt(0); }

    void Raise(Unit unit) { unit.hp = Best(); } // expect: PCS0536

    int Best() => units[0].hp;

    void Roll(Unit unit) { unit.hp = pick(); } // expect: PCS0536 PCS1260

    void From(List<Unit> list) { Mark(list[0]); } // expect: PCS0536

    void Mark(Unit unit) { unit.hp += units[1].hp; } // expect: PCS0536

    [Simulate]
    void Tick()
    {
        Next(units[at]); // expect: PCS0536
        Next(units[2]);
        Turn(units[order[0]]); // expect: PCS0536
        Turn(units[1]);
        Raise(units[2]); // expect: PCS0536
        Roll(units[2]); // expect: PCS0536
        From(units);
        Raise(own);
        Roll(own);
        Mark(own);
    }
}
