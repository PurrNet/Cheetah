// What constant_reads.mjs --csharp checks: which of a C# game's tables it only reads (compiler/src/constant_reads.h). Behind
// each is what it has to be. No name is there twice, so a name in the C# is a mention of it, wherever it is: in the other part of
// a class, another file, a lambda, an attribute or an initializer. `nameof` is a text, and no mention.

using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public struct Spot { public int x; public int y; }

public class Row
{
    public int hp;
    public Spot at;
    public int Twice() => hp * 2;
}

public static partial class Tables
{
    public static readonly int[] ByIndex = { 1, 2, 3 }; // constant
    public static readonly int[] Counted = { 1, 2, 3 }; // constant
    public static readonly List<int> GoneOver = new List<int> { 1, 2 }; // constant
    public static readonly Spot[] Plain = { new Spot { x = 1 }, new Spot { x = 2 } }; // constant
    public static readonly int[] Asked = { 1, 2 }; // constant
    public static readonly int[] Summed = { 1, 2 }; // constant
    public static readonly int[] InAField = { 1, 2 }; // constant
    public static readonly int[] InALambda = { 3, 2 }; // constant
    public static readonly int[] InAProperty = { 3, 2 }; // constant
    public static readonly int[] GivenByAProperty = { 3, 2 }; // constant
    public static readonly int[] InASwitch = { 3, 2 }; // constant
    public static readonly int[] InAText = { 3, 2 }; // constant
    public static readonly int[] InANameOf = { 3, 2 }; // constant
    public static readonly Row[] RowsRead = { new Row { hp = 1 }, new Row { hp = 2 } }; // constant
    public static readonly Row Alone = new Row { hp = 1 }; // constant

    public static readonly Row[] InALocal = { new Row { hp = 1 } }; // object
    public static readonly Row[] RowsGoneOver = { new Row { hp = 1 } }; // object
    public static readonly Row[] RowsSet = { new Row { hp = 1 } }; // object
    public static readonly Row[] RowsGiven = { new Row { hp = 1 } }; // object
    public static readonly Row[] RowsAsked = { new Row { hp = 1 } }; // object
    public static readonly Row[] RowsFiltered = { new Row { hp = 1 } }; // object
    public static readonly int[] Set = { 1, 2 }; // object
    public static readonly int[] Stepped = { 1, 2 }; // object
    public static readonly int[] Sorted = { 3, 2 }; // object
    public static readonly int[] ByReference = { 3, 2 }; // object
    public static readonly int[] HandedByReference = { 3, 2 }; // object
    public static readonly int[] Handed = { 3, 2 }; // object
    public static readonly int[] HandedToAGeneric = { 3, 2 }; // object
    public static readonly int[] Extended = { 3, 2 }; // object
    public static readonly List<int> AddedTo = new List<int> { 3, 2 }; // object
    public static readonly List<int> AddedToInAMethod = new List<int> { 3, 2 }; // object
    public static readonly int[] InAComponent = { 3, 2 }; // object
    public static readonly int[] AFieldItself = { 3, 2 }; // object
    public static readonly int[] KeptByAProperty = { 3, 2 }; // object
    public static readonly Row InAnother = new Row { hp = 1 }; // object
    public static readonly Row[] HasAnother = { InAnother, InAnother }; // object
}
