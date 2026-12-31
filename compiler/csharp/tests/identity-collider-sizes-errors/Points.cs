// What a kind of collider has that the match can't change or read, each with a line that does what it can.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Points : SimulatedIdentity
{
    public PolygonCollider2D shape;
    public PolygonCollider2D shown;
    PolygonCollider2D own;
    public int count;

    void Awake() => own = GetComponent<PolygonCollider2D>();

    [Simulate]
    void Cut()
    {
        own.pathCount = 2; // expect: PCS0510
        shape.pathCount = 1; // expect: PCS0510
        count = shape.pathCount; // expect: PCS0510
        var box = GetComponent<BoxCollider2D>();
        box.autoTiling = true; // expect: PCS0510
        if ((box.size = Vector2.one).x > 0) // expect: PCS0533
            count++;
        View(() => own.pathCount = 2);
        View(() => GetComponent<BoxCollider2D>().autoTiling = true);
    }

    [View]
    void Show()
    {
        shown.pathCount = 1;
    }
}
