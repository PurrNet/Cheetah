using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// An element of what no place holds: of what a method gives, of one of two, of one that's made there
public class Copied : SimulatedIdentity
{
    public struct Parcel { public int count; }

    public int age, last;
    public bool open;
    public List<int> list = new List<int>(), others = new List<int>();
    public Dictionary<int, int> map = new Dictionary<int, int>();
    public Parcel[] parcels = new Parcel[4];

    int Bump(int by) { age += by; return age; }
    List<int> Held(int by) { Bump(by); return list; }
    Dictionary<int, int> Mapped(int by) { Bump(by); return map; }
    Parcel[] Stocked() => parcels;
    List<int> Made() => new List<int> { 1 };

    [Simulate]
    void Elements()
    {
        Held(1)[0] = 5; // expect: PCS0403
        Held(1)[Bump(1) - 1] += Bump(2); // expect: PCS0403
        Mapped(1)[Bump(2)]++; // expect: PCS0403 PCS0918
        Stocked()[0].count = 3; // expect: PCS0403
        last = Held(1)[1] += 2; // expect: PCS0403
        Made()[0] = 3; // expect: PCS0403
        (open ? list : others)[1] = 4; // expect: PCS0403
        (open ? list : others).Add(4); // expect: PCS0403
        new List<int> { 1, 2 }[0] = Bump(1); // expect: PCS0403
        list.ToArray()[1] = Bump(1); // expect: PCS0403
    }

    // A `when` that changes what the switch tests, where no line can go before it
    [Simulate]
    void Turns()
    {
        last = Bump(1) + age switch { 1 when Bump(2) > 1 => 3, 1 => 4, _ => 5 }; // expect: PCS0148
        last = open ? list[last] switch { 1 when Held(1)[0] > 1 => 3, 1 => 4, _ => 5 } : 0; // expect: PCS0148
    }
}
