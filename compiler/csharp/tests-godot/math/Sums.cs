using Godot;
using PurrNet.Cheetah;

// Mathf's and the vectors' methods whose rule isn't Purr's, or Unity's: worked out in a match by
// compiler/tests/e2e/godot_math_test.c, which has what Godot answers
public struct Main : IScene { }

public struct Sums : ISingleton
{
    public float round, roundDown, lerpAngle, lerpAngleFar, inverseLerp, remap, wrap, wrapBack, difference, toward, posMod, snapped, pingPong;
    public int roundToInt, wrapInt, posModInt;
    public bool near, apart, zero;
    public Vector2 direction, limited, slid, mirrored, projected, rounded, across, left;
    public Vector3 direction3, limited3, slid3, snapped3, turned3;
    public float angleTo, angleToPoint, angleTo3, signed3, farSquared, turn;
    public Vector3 euler;
    public float gateRoll;
    public Color orange, gray, clear, hex, brief, spelled, faded, dimmed, whole, wide, html;
    public Rect2 ahead, behind, both;
    public Quaternion arc, arcBack, arcSide, arcSame, arcFar;
    public int order, orderFlat;
    public int halfFlat, halfDeep;
    public int hashCell, hashAt, hashZero, hashNegative, hashGd, hashTurn, hashTint, hashNumber;
    // GD.RandRange(int, int) at int's ends: how many of 64 rolls gave each end (both ends included)
    public int top, belowTop, bottom, aboveBottom, swappedLow, swappedHigh, swappedOut, wholeNegative, wholePositive;
}

public static class Logic
{
    [Simulate]
    static void Step(ref Sums s)
    {
        float half = 2.5f;
        int one = 1;
        s.round = Mathf.Round(half);
        s.roundDown = Mathf.Round(-half);
        s.roundToInt = Mathf.RoundToInt(half);
        s.lerpAngle = Mathf.LerpAngle(half + 0.5f, -3.0f, 0.5f);
        s.lerpAngleFar = Mathf.LerpAngle(0.0f, half - 1.5f, 2.0f);
        s.inverseLerp = Mathf.InverseLerp(0.0f, 2.0f, half + 2.5f);
        s.remap = Mathf.Remap(half + 2.5f, 0.0f, 2.0f, 10.0f, 20.0f);
        s.wrap = Mathf.Wrap(half, -1.0f, 1.0f);
        s.wrapBack = Mathf.Wrap(-half, 0.0f, 1.0f);
        s.wrapInt = Mathf.Wrap(one - 2, 0, 5);
        s.difference = Mathf.AngleDifference(half + 0.5f, -3.0f);
        s.toward = Mathf.RotateToward(half + 0.5f, -3.0f, 0.1f);
        s.posMod = Mathf.PosMod(-half, 2.0f);
        s.posModInt = Mathf.PosMod(one - 4, 5);
        s.snapped = Mathf.Snapped(half + 0.2f, 0.5f);
        s.pingPong = Mathf.PingPong(half, 2.0f);
        s.near = Mathf.IsEqualApprox(half * 1000.0f, 2500.001f);
        s.apart = Mathf.IsEqualApprox(half, 2.501f);
        s.zero = Mathf.IsZeroApprox(half - 2.5f);

        var v = new Vector2(3, 4);
        var side = new Vector2(half - 2.5f, 1);
        s.direction = side.DirectionTo(v);
        s.limited = v.LimitLength(half);
        s.slid = v.Slide(side);
        s.mirrored = v.Reflect(side);
        s.projected = v.Project(new Vector2(2, 0));
        s.rounded = (v / 2.0f).Round();
        s.left = v % new Vector2(half, 1.5f) % 0.75f;
        s.across = v.Orthogonal();
        s.angleTo = side.AngleTo(v);
        s.angleToPoint = side.AngleToPoint(v);

        s.farSquared = v.DistanceSquaredTo(side - v);
        s.turn = side.Cross(v - side);
        s.euler = Quaternion.FromEuler(new Vector3(0.3f, -half + 0.5f, 0.4f)).GetEuler();
        s.gateRoll = Quaternion.FromEuler(new Vector3(0, 0, -1.35f)).GetEuler().Z;

        var w = new Vector3(half - 0.5f, 3, 6);
        s.direction3 = Vector3.Zero.DirectionTo(w);
        s.limited3 = w.LimitLength(3.5f);
        s.slid3 = w.Slide(Vector3.Up);
        s.snapped3 = w.Snapped(new Vector3(0.75f, 2, 4));
        s.turned3 = w.Rotated(Vector3.Up, half);
        s.angleTo3 = w.AngleTo(Vector3.Up);
        s.signed3 = w.SignedAngleTo(Vector3.Right, Vector3.Down);

        s.orange = Colors.Orange;
        s.gray = Colors.Gray;
        s.clear = Colors.Transparent;
        s.hex = new Color("ff8800");
        s.brief = new Color("#f808");
        s.spelled = new Color("light blue");
        s.faded = new Color("#ff880080", 0.25f);
        s.dimmed = new Color(Colors.Red, half - 2.0f);
        s.whole = new Color(0xff880080);
        s.wide = new Color(18410822155055104);
        s.html = Color.FromHtml("ff8800");

        s.ahead = new Rect2(v, 30.0f, half);
        s.behind = new Rect2(1.0f, 2.0f, v);
        s.both = new Rect2(v, side);

        s.arc = new Quaternion(w, new Vector3(3, -1, half));
        s.arcBack = new Quaternion(Vector3.Up, Vector3.Down);
        s.arcSide = new Quaternion(Vector3.Right, Vector3.Left);
        s.arcSame = new Quaternion(Vector3.Up * 2.0f, Vector3.Up * 5.0f);
        s.arcFar = new Quaternion(Vector3.Zero, Vector3.Up);

        // By x, then by y, then by z
        if (w < w + Vector3.Back) s.order |= 1;
        if (w > new Vector3(1, 9, 9)) s.order |= 2;
        if (w <= new Vector3(2, 3, 6)) s.order |= 4;
        if (w < new Vector3(2, 2, 9)) s.order |= 8;
        if (new Vector2I(1, 5) < new Vector2I(2, 0)) s.orderFlat |= 1;
        if (new Vector2I(1, 5) >= new Vector2I(1, 5)) s.orderFlat |= 2;
        if (new Vector3I(1, 5, 2) > new Vector3I(1, 5, 1)) s.orderFlat |= 4;
        if (v < side) s.orderFlat |= 8;

        // Whole numbers, so half of one is cut short
        s.halfFlat = new Vector2I(3, 4).LengthSquared() / 2;
        s.halfDeep = new Vector3I(1, 2, 2).LengthSquared() / 2;

        s.hashCell = new Vector3I(1, 2, 3).GetHashCode();
        s.hashAt = (w + Vector3.Up).GetHashCode();
        s.hashZero = Vector3.Zero.GetHashCode();
        s.hashNegative = (-Vector3.Zero).GetHashCode();
        s.hashGd = GD.Hash(new Vector2I(4, 5));
        s.hashTurn = new Quaternion(0, 0, 0, 1).GetHashCode();
        s.hashTint = new Color(1, 0.5f, 0.25f, 1).GetHashCode();
        s.hashNumber = half.GetHashCode();

        for (int i = 0; i < 64; i++)
        {
            int high = GD.RandRange(2147483646, 2147483647);
            if (high == 2147483647) s.top += 1;
            if (high == 2147483646) s.belowTop += 1;
            int low = GD.RandRange(-2147483647, -2147483647 - 1);
            if (low == -2147483647 - 1) s.bottom += 1;
            if (low == -2147483647) s.aboveBottom += 1;
            int swapped = GD.RandRange(3, 1);
            if (swapped == 1) s.swappedLow += 1;
            else if (swapped == 3) s.swappedHigh += 1;
            else if (swapped != 2) s.swappedOut += 1;
            int whole = GD.RandRange(-2147483647 - 1, 2147483647);
            if (whole < 0) s.wholeNegative += 1;
            else s.wholePositive += 1;
        }
    }
}
