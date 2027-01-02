// The other part of it, and what uses them (Tables.cs)

using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public static partial class Tables
{
    public static int First => InAProperty[0];
    public static int[] All => GivenByAProperty;
    public static int[] Kept => KeptByAProperty;
    public static int Middle(this int[] of) => of[of.Length / 2];
    public static T Last<T>(T[] of) => of[of.Length - 1];
    public static void Fill(int[] of) { of[0] = 1; }
    public static bool Keeps(int one) { AddedToInAMethod.Add(one); return one > 0; }
    public static void Bump(ref int one) { one++; }
}

[CreateAssetMenu]
public class Card : ScriptableObject
{
    public int price;
    public List<int> costsRead; // constant
    public List<int> costsGoneOver; // constant
    public List<Spot> spotsRead; // constant
    public List<int> costsInALocal; // object
    public int[] costsKept; // object
}

public class User : SimulatedIdentity
{
    public Card card;
    public int seen = Tables.InAField[1];
    public int[] usual = Tables.AFieldItself;
    public int[] own;
    [Tooltip(nameof(Tables.InANameOf))] public int told;

    [Simulate]
    void Reads()
    {
        seen += Tables.ByIndex[seen & 1] + Tables.Counted.Length + Tables.First;
        foreach (var one in Tables.GoneOver) seen += one;
        var spot = Tables.Plain[0];
        spot.x = 4;
        seen += spot.x + (Tables.Asked.Contains(2) ? 1 : 0) + Array.IndexOf(Tables.Asked, 1) + Tables.Summed.Sum();
        var order = new List<int> { 0, 1 };
        order.Sort((a, b) => Tables.InALambda[a].CompareTo(Tables.InALambda[b]));
        seen += order[0] + told switch { 1 => Tables.InASwitch[0], _ => Tables.InASwitch[1] };
        seen += $"{Tables.InAText[0]} and {Tables.InAText.Length}".Length + nameof(Tables.InANameOf).Length;
        seen += Tables.RowsRead[1].hp + Tables.RowsRead[0].at.x + Tables.Alone.hp;
    }

    [Simulate]
    void Changes()
    {
        var row = Tables.InALocal[0];
        row.hp = 3;
        foreach (var each in Tables.RowsGoneOver) each.hp--;
        Tables.RowsSet[0].hp += 2;
        seen += HpOf(Tables.RowsGiven[0]) + Tables.RowsAsked[0].Twice();
        var strong = Tables.RowsFiltered.Where(each => each.hp > 0).ToList();
        if (strong.Count > 0) strong[0].hp = 9;
        Tables.Set[0] = 5;
        Tables.Stepped[1]++;
        Array.Sort(Tables.Sorted);
        ref var place = ref Tables.ByReference[0];
        place = 4;
        Tables.Bump(ref Tables.HandedByReference[1]);
        Tables.Fill(Tables.Handed);
        seen += Tables.Last(Tables.HandedToAGeneric) + Tables.Extended.Middle() + Tables.All[0];
        Tables.AddedTo.Add(1);
        var order = new List<int> { 0, 1 };
        order.RemoveAll(one => Tables.Keeps(one));
        own = Tables.InAComponent;
        own = Tables.Kept;
        Tables.HasAnother[0].hp = 7;
    }

    [Simulate]
    void Cards()
    {
        seen += card.price + card.costsRead[0] + card.costsRead.Count + card.spotsRead[0].x;
        foreach (var one in card.costsGoneOver) seen += one;
        var costs = card.costsInALocal;
        costs[0] = 2;
        own = card.costsKept;
    }

    static int HpOf(Row row) => row.hp;
}
