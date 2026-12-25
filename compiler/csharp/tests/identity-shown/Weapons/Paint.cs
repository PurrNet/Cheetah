// Every type a made event carries, each handed to plain C# that says what it was given: the harness plays the line
// from an event's bytes, so each value comes back through the reader ShownValues has for its type, part by part.
using System.Globalization;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;

public enum Tint { Plain, Warm, Cold }

public struct Painted : IEvent
{
    public bool on;
    public byte level;
    public int count;
    public long big;
    public float amount;
    public double fine;
    public Tint tint;
    public Vector2 at2;
    public Vector3 at3;
    public Vector4 at4;
    public Vector2Int cell2;
    public Vector3Int cell3;
    public Quaternion turn;
    public Color color;
    public float2 f2;
    public float3 f3;
    public float4 f4;
    public int2 i2;
    public int3 i3;
    public quaternion q;
    public Entity who;
}

public struct Dried : IEvent { }

public partial class Painter : SimulatedIdentity
{
    public int strokes;
    public int ticks;
    public Palette palette;

    // The simulation's own: the entity sends itself the events below, a Painted with no two parts alike
    [Simulate]
    void Brush()
    {
        ticks += 1;
        if (ticks % 13 == 6)
            entity.Send(new Painted
            {
                on = true, level = 200, count = -7 - ticks, big = 5000000000L + ticks, amount = 1.5f, fine = 0.1, tint = Tint.Cold,
                at2 = new Vector2(1, 2), at3 = new Vector3(3, 4, 5), at4 = new Vector4(6, 7, 8, 9),
                cell2 = new Vector2Int(10, 11), cell3 = new Vector3Int(12, 13, 14),
                turn = new Quaternion(0.125f, 0.25f, 0.375f, 0.5f), color = new Color(0.5f, 0.625f, 0.75f, 0.875f),
                f2 = new float2(15, 16), f3 = new float3(17, 18, 19), f4 = new float4(20, 21, 22, 23),
                i2 = new int2(24, 25), i3 = new int3(26, 27, 28), q = new quaternion(1.125f, 1.25f, 1.375f, 1.5f),
                who = entity,
            });
        if (ticks % 17 == 9)
            entity.Send(new Dried());
    }

    // Four lines in one View: one made event with every value
    [On<Painted>]
    void OnPainted(Painted painted)
    {
        strokes += 1;
        View(() =>
        {
            palette.Numbers(painted.on, painted.level, painted.count, painted.big, painted.amount, painted.fine, painted.tint);
            palette.Unitys(painted.at2, painted.at3, painted.at4, painted.cell2, painted.cell3, painted.turn, painted.color);
            palette.Mathematics(painted.f2, painted.f3, painted.f4, painted.i2, painted.i3, painted.q);
            palette.Whose(painted.who);
        });
    }

    // A View after a `return` is played where it is passed, handed the field as it was then
    [On<Dried>]
    void OnDried(Dried dried)
    {
        if (strokes < 2)
            return;
        strokes -= 2;
        View(() => palette.left = strokes);
    }
}

// Plain C#: says each value as it got it, the same text on every machine
public class Palette : MonoBehaviour
{
    public int left;

    static string R(float v) => v.ToString("R", CultureInfo.InvariantCulture);

    public void Numbers(bool on, byte level, int count, long big, float amount, double fine, Tint tint) =>
        PlayerPrefs.SetString("numbers", on + " " + level + " " + count + " " + big + " " + R(amount) + " " + fine.ToString("R", CultureInfo.InvariantCulture) + " " + tint);

    public void Unitys(Vector2 at2, Vector3 at3, Vector4 at4, Vector2Int cell2, Vector3Int cell3, Quaternion turn, Color color) =>
        PlayerPrefs.SetString("unity", R(at2.x) + " " + R(at2.y) + " | " + R(at3.x) + " " + R(at3.y) + " " + R(at3.z) + " | " + R(at4.x) + " " + R(at4.y) + " " + R(at4.z) + " " + R(at4.w)
            + " | " + cell2.x + " " + cell2.y + " | " + cell3.x + " " + cell3.y + " " + cell3.z + " | " + R(turn.x) + " " + R(turn.y) + " " + R(turn.z) + " " + R(turn.w)
            + " | " + R(color.r) + " " + R(color.g) + " " + R(color.b) + " " + R(color.a));

    public void Mathematics(float2 f2, float3 f3, float4 f4, int2 i2, int3 i3, quaternion q) =>
        PlayerPrefs.SetString("mathematics", R(f2.x) + " " + R(f2.y) + " | " + R(f3.x) + " " + R(f3.y) + " " + R(f3.z) + " | " + R(f4.x) + " " + R(f4.y) + " " + R(f4.z) + " " + R(f4.w)
            + " | " + i2.x + " " + i2.y + " | " + i3.x + " " + i3.y + " " + i3.z + " | " + R(q.value.x) + " " + R(q.value.y) + " " + R(q.value.z) + " " + R(q.value.w));

    public void Whose(Entity who) => PlayerPrefs.SetString("whose", who.birth + " " + who.lineage);
}
