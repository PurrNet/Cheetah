// GetHashCode and math.hash of what a game keeps: the numbers Unity gives, held to Unity's own by
// compiler/tests/e2e/hashes_run_test.c.

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;

public struct Main : IScene { }

public enum Kind { Grass, Rock = 7 }

public struct Given : ISingleton
{
    public Vector2 flat;
    public Vector3 at;
    public Vector4 wide;
    public Quaternion turn;
    public Color tint;
    public Vector2Int tile;
    public Vector3Int cell;
    public float2 flatM;
    public float3 atM;
    public float4 wideM;
    public quaternion turnM;
    public int2 tileM;
    public int3 cellM;
    public int4 four;
    public float number;
    public int whole;
    public long big;
    public bool on;
    public char letter;
    public byte small;
    public Kind kind;
}

public struct Hashed : ISingleton
{
    public int flat, at, wide, turn, tint, tile, cell;
    public int flatM, atM, wideM, turnM, tileM, cellM, four;
    public int number, whole, big, on, letter, small, kind;
    public int cast, ofUnity, six, half, byCount, together;
    public long kept;
    public bool high, same;
    public int purrTile, purrCell;
}

public static class Hashes
{
    [Simulate]
    static void Own(Given g, ref Hashed h)
    {
        h.flat = g.flat.GetHashCode();
        h.at = (g.at + g.at).GetHashCode();
        h.wide = g.wide.GetHashCode();
        h.turn = g.turn.GetHashCode();
        h.tint = g.tint.GetHashCode();
        h.tile = g.tile.GetHashCode();
        h.cell = g.cell.GetHashCode();
        h.flatM = g.flatM.GetHashCode();
        h.atM = g.atM.GetHashCode();
        h.wideM = g.wideM.GetHashCode();
        h.turnM = g.turnM.GetHashCode();
        h.tileM = g.tileM.GetHashCode();
        h.cellM = g.cellM.GetHashCode();
        h.four = g.four.GetHashCode();
        h.number = g.number.GetHashCode();
        h.whole = g.whole.GetHashCode();
        h.big = g.big.GetHashCode();
        h.on = g.on.GetHashCode();
        h.letter = g.letter.GetHashCode();
        h.small = g.small.GetHashCode();
        h.kind = g.kind.GetHashCode();
        h.together = g.at.GetHashCode() * 31 + g.cell.GetHashCode();
    }

    // A uint, for as long as the sum it's in stays one
    [Simulate]
    static void Sums(Given g, ref Hashed h)
    {
        h.cast = (int)math.hash(g.cellM);
        h.ofUnity = unchecked((int)math.hash(g.at));
        h.six = (int)(math.hash(g.cellM) % 6);
        h.half = (int)((math.hash(g.atM) >> 1) & 0xFFFF);
        h.byCount = (int)(math.hash(g.tileM) % g.whole);
        h.kept = math.hash(g.four);
        h.high = math.hash(g.cellM) > 2147483648u;
        h.same = math.hash(g.cellM) == math.hash(g.cellM);
    }

    [Simulate]
    static void Purr(Given g, ref Hashed h)
    {
        h.purrTile = PurrNet.Cheetah.Math.Hash(g.tile);
        h.purrCell = PurrNet.Cheetah.Math.Hash(g.cell);
    }
}
