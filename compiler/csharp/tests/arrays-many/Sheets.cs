using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Cell { public int hp; public bool lit; public void Hit(int by) { hp -= by; if (hp < 0) hp = 9; } }

[Serializable]
public class Tile
{
    public int kind = 2;
    public string label = "t";
    public int[] marks = new int[2];
    public void Mark(int by) { kind += by; label = kind % 2 == 0 ? "even" : "odd"; marks[by % 2]++; }
}

// A map of rooms, each with a sheet of its own
[Serializable]
public class Room { public int[,] floor = new int[2, 3]; public int seen; }

// What an array of more dimensions holds: structs changed where they are, classes, text, arrays of its own; one of three
// dimensions; one in a class, in a list, handed to a method that changes it, by `ref`, and given by one.
public class Sheets : SimulatedIdentity
{
    public int ticks;
    Cell[,] cells = new Cell[3, 4];
    Tile[,] tiles = new Tile[2, 2];
    string[,] names = { { "a", "bb" }, { "ccc", "" }, { "e", "f" } };
    int[,,] cube = new int[3, 4, 5];
    int[,][] rows = new int[2, 2][];
    List<Room> rooms = new List<Room>();
    List<int[,]> kept = new List<int[,]>();
    public int cellSum, tileSum, nameSum, cubeSum, rowSum, roomSum, keptSum, bounds;

    static void Bump(int[,] of, int x, int by) { of[x, 1] += by; of[0, 0]--; }
    static void Grow(ref int[,] of) { of = new int[of.GetLength(0) + 1, 2]; of[of.GetUpperBound(0), 1] = 5; }

    [Simulate]
    void Start2()
    {
        ticks++;
        if (ticks > 1) return;
        for (int x = 0; x < 2; x++)
            for (int y = 0; y < 2; y++)
            {
                tiles[x, y] = new Tile { kind = x * 2 + y };
                rows[x, y] = new int[x + y + 1];
            }
        rooms.Add(new Room());
        rooms.Add(new Room { seen = 3 });
    }

    [Simulate]
    void Cells()
    {
        int x = ticks % 3, y = ticks * 3 % 4;
        cells[x, y].hp += ticks;
        cells[x, y].lit = !cells[x, y].lit;
        cells[(x + 1) % 3, y].Hit(2);
        cellSum = 0;
        foreach (var c in cells) cellSum = cellSum * 3 % 100003 + c.hp + (c.lit ? 1 : 0);
    }

    [Simulate]
    void Tiles()
    {
        tiles[ticks % 2, 1].Mark(ticks % 3);
        tiles[1, ticks % 2].kind--;
        var t = tiles[0, 0];
        t.kind += 2;
        t.marks[1] += 3;
        tileSum = 0;
        foreach (var each in tiles) tileSum = tileSum * 7 % 100003 + each.kind + each.label.Length + each.marks[0] * 2 + each.marks[1];
        foreach (var each in tiles) each.kind %= 50;
    }

    [Simulate]
    void Words()
    {
        names[ticks % 3, ticks % 2] += "x";
        if (names[2, 0].Length > 4) names[2, 0] = "";
        nameSum = 0;
        for (int i = 0; i < names.GetLength(0); i++)
            for (int j = 0; j < names.GetLength(1); j++)
                nameSum = nameSum * 5 % 100003 + names[i, j].Length;
    }

    [Simulate]
    void Cube()
    {
        cube[ticks % 3, ticks % 4, ticks % 5] += ticks;
        cube[2, 3, 4]++;
        cubeSum = cube.Length;
        for (int z = 0; z < cube.GetLength(2); z++)
            for (int y = 0; y < cube.GetLength(1); y++)
                for (int x = 0; x < cube.GetLength(0); x++)
                    cubeSum = cubeSum * 3 % 100003 + cube[x, y, z];
        int[,,] small = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, ticks } } };
        foreach (int v in small) cubeSum += v;
        cubeSum += small[1, 0, 1] * 10 + small.Rank;
    }

    [Simulate]
    void Rows()
    {
        rows[1, 1][ticks % 3] += 2;
        rows[0, 1][ticks % 2]++;
        rowSum = rows[1, 1][0] + rows[1, 1][1] * 3 + rows[1, 1][2] * 5 + rows[0, 1][1] * 7 + rows[1, 0].Length;
    }

    [Simulate]
    void Rooms()
    {
        var room = rooms[ticks % 2];
        room.floor[1, ticks % 3] += ticks;
        room.seen++;
        rooms[1].floor[0, 2]++;
        roomSum = 0;
        foreach (var r in rooms)
        {
            roomSum += r.seen;
            foreach (int f in r.floor) roomSum = roomSum * 3 % 100003 + f;
        }
    }

    [Simulate]
    void Kept()
    {
        var made = new int[2 + ticks % 2, 3];
        Bump(made, 1, ticks);
        if (kept.Count < 5) kept.Add(made);
        else kept[ticks % 5] = made;
        int[,] grown = new int[1, 1];
        Grow(ref grown);
        Grow(ref grown);
        keptSum = grown.Length + grown[2, 1] + grown[1, 1];
        foreach (var k in kept)
            foreach (int v in k) keptSum = keptSum * 3 % 100003 + v;
        bounds = made.GetLength(0) * 100 + made.GetUpperBound(1) * 10 + made.GetLowerBound(0) + made.Rank;
        int[,] alias = cube.Length > 0 ? made : grown;
        bounds += alias.Length;
    }
}
