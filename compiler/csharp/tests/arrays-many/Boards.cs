using System;
using PurrNet.Cheetah;
using UnityEngine;

// Arrays of two dimensions as games have them: a board of falling pieces, a life, a flood, a shape table turned, and
// arrays longer than a literal, which a field starts with. Held tick by tick to what C# itself gives
// (arrays-many.csharp.expected).
public class Boards : SimulatedIdentity
{
    const int Width = 7, Height = 11, Side = 24;
    static readonly int[,] Tee = { { 0, 1, 0 }, { 1, 1, 1 } };

    public int ticks;
    int[,] well = new int[Width, Height];
    int[,] piece;
    int px, py;
    public int rows, landed, wellHash;

    [Simulate]
    void Count() { ticks++; }

    static int[,] Turned(int[,] shape)
    {
        int w = shape.GetLength(0), h = shape.GetLength(1);
        var turned = new int[h, w];
        for (int x = 0; x < w; x++)
            for (int y = 0; y < h; y++)
                turned[h - 1 - y, x] = shape[x, y];
        return turned;
    }

    static int Hash(int[,] cells)
    {
        int h = cells.GetLength(0) * 31 + cells.GetLength(1);
        foreach (int c in cells) h = h * 31 % 1000003 + c;
        return h;
    }

    bool Fits(int[,] shape, int atX, int atY)
    {
        for (int x = 0; x < shape.GetLength(0); x++)
        {
            for (int y = 0; y <= shape.GetUpperBound(1); y++)
            {
                if (shape[x, y] == 0) continue;
                if (atX + x < 0 || atX + x >= Width || atY + y >= Height) return false;
                if (well[atX + x, atY + y] != 0) return false;
            }
        }
        return true;
    }

    [Simulate]
    void Fall()
    {
        if (ticks == 1 || piece.Length == 0)
        {
            piece = (int[,])Tee.Clone();
            px = ticks * 3 % (Width - 2);
            py = 0;
        }
        if (ticks % 4 == 0)
        {
            var turned = Turned(piece);
            if (Fits(turned, px, py)) piece = turned;
        }
        for (int drop = 0; drop < 3; drop++)
        {
            if (Fits(piece, px, py + 1)) { py++; continue; }
            for (int x = 0; x < piece.GetLength(0); x++)
                for (int y = 0; y < piece.GetLength(1); y++)
                    if (piece[x, y] != 0 && px + x < Width) well[px + x, py + y] = ticks % 5 + 1;
            landed++;
            piece = new int[0, 0];
            break;
        }
        for (int y = Height - 1; y >= 0; y--)
        {
            int full = 0;
            for (int x = 0; x < Width; x++) if (well[x, y] != 0) full++;
            if (full < Width - 2) continue;
            for (int up = y; up > 0; up--)
                for (int x = 0; x < Width; x++) well[x, up] = well[x, up - 1];
            for (int x = 0; x < Width; x++) well[x, 0] = 0;
            rows++;
        }
        if (landed % 7 == 6) { Array.Clear(well, 0, well.Length); landed++; }
        wellHash = Hash(well);
    }

    // A life on a board that wraps
    bool[,] alive = new bool[Side, Side];
    public int living;

    [Simulate]
    void Live()
    {
        if (ticks == 1)
            for (int x = 0; x < Side; x++)
                for (int y = 0; y < Side; y++)
                    alive[x, y] = (x * 7 + y * 13 + x * y) % 5 < 2;
        bool[,] next = new bool[Side, Side];
        living = 0;
        for (int x = 0; x < alive.GetLength(0); x++)
        {
            for (int y = 0; y < alive.GetLength(1); y++)
            {
                int near = 0;
                for (int dx = -1; dx <= 1; dx++)
                    for (int dy = -1; dy <= 1; dy++)
                        if ((dx != 0 || dy != 0) && alive[(x + dx + Side) % Side, (y + dy + Side) % Side]) near++;
                next[x, y] = near == 3 || alive[x, y] && near == 2;
                if (next[x, y]) living++;
            }
        }
        alive = next;
    }

    // Longer than a literal, of one dimension
    int[] heat = new int[1000];
    float[] trail = new float[Width * Height * 5];
    public int warm, handed;

    static int Sum(int[] values) { int t = values.Length; foreach (int v in values) t += v; return t; }

    [Simulate]
    void Warm()
    {
        heat[ticks * 37 % heat.Length] += ticks;
        heat[999] = heat[999] / 2 + ticks;
        trail[trail.Length - ticks] = ticks * 0.5f;
        warm = Sum(heat) + trail.Length + (int)trail[384];
        handed = Sum(new int[ticks * 20]) + Sum(new int[300]);
    }
}
