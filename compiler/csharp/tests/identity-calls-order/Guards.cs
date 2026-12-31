// A value that is read again after something has changed it: what a `switch` tests and what its patterns name, once a `when`
// did something. And what is made for nothing but what it's made of, and texts with characters that mean something here.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Guards : SimulatedIdentity
{
    public int age, shots;
    public int? may;
    public bool open;
    public string text;
    public Pair pair;
    public List<int> list = new List<int> { 5, 6, 7 };

    bool Raise(int by)
    {
        age += by;
        may = null;
        pair = new Pair(by, age);
        return by % 2 == 1;
    }

    int Next(int by)
    {
        age += by;
        return by;
    }

    [Simulate]
    void Cases()
    {
        switch (age)
        {
            case 1 when Raise(2):
                break;
            case 1:
                shots += 10;
                break;
        }
        switch (age)
        {
            case var years when Raise(1):
                text = $"{years}";
                break;
            case var years:
                shots = years;
                break;
        }
        switch (may)
        {
            case int there when Raise(1):
                shots = there;
                break;
            case null:
                shots = 0;
                break;
        }
        switch ((age, Next(1)))
        {
            case (1, 1):
                shots = 1;
                break;
        }
        switch (pair)
        {
            case { a: 1 } when Raise(2):
                break;
            case { a: 1, b: var b }:
                shots = b;
                break;
        }
        // (one that only looks changes nothing, nor does a guard nothing is read after)
        switch (age)
        {
            case 1 when open:
                break;
            case 1 when Raise(3):
                break;
        }
        int years2 = age;
        switch (years2)
        {
            case 1 when Raise(3):
                break;
            case 1:
                shots = years2;
                break;
        }
    }

    // The same field by its whole name, another object's, and an element of a list
    [Simulate]
    void Whole()
    {
        switch (this.age)
        {
            case 1 when Raise(2):
                break;
            case 1:
                shots += 10;
                break;
        }
        var mate = GetComponent<Guards>();
        switch (mate.age)
        {
            case 1 when mate.Raise(2):
                break;
            case 1:
                shots += 10;
                break;
        }
        shots = this.age switch { 1 when Raise(2) => 5, 1 => 12, _ => 0 };
        shots = mate.list[age % 3] switch { 5 when Raise(2) => 5, 5 => 12, _ => 0 };
        int first = list[0] switch { var it => Next(1) + it };
        shots = first;
    }

    [Simulate]
    void Arms()
    {
        shots = age switch { 1 when Raise(2) => 5, 1 => 12, _ => 0 };
        shots = age switch { var years when Raise(2) => years, var years => Next(1) + years };
        shots = pair switch { { a: var a } when Raise(3) => a, _ => 0 };
        if (open && age switch { 1 when Raise(2) => 5, 1 => 12, _ => 0 } > 3)
            shots = 2;
    }

    // What nothing takes is worked out all the same, and has a type
    [Simulate]
    void Unused()
    {
        var one = new List<int> { Next(1), Next(2) };
        var map = new Dictionary<int, int> { [Next(1)] = Next(2) };
        var either = open ? new List<int> { Next(1) } : new List<int>();
        var (made, years) = (new List<int> { Next(1) }, Next(2));
        _ = new[] { Next(1) };
        new List<int> { Next(3) };
        new Pair { a = Next(4) };
        int? nothing = null;
        shots = years;
    }

    // Any character is the game's own
    [Simulate]
    void Texts()
    {
        age = Next(1);
        text = "A\uFDD0\uE000B" + Next(2);
        text = $"\uFDD0{Next(3)}\uFDD1\uE001\uF8FF";
        text = "a	b" + Next(4);
    }
}
