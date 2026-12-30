// Minimal stand-ins for Godot 4 .NET math types (matching GodotSharp 4.x public signatures).
using System;

namespace Godot
{
    public enum EulerOrder { Xyz = 0, Xzy = 1, Yxz = 2, Yzx = 3, Zxy = 4, Zyx = 5 }

    public struct Vector2 : IEquatable<Vector2>
    {
        public float X;
        public float Y;

        public Vector2(float x, float y) { X = x; Y = y; }

        public static Vector2 Zero => new Vector2(0, 0);
        public static Vector2 One => new Vector2(1, 1);
        public static Vector2 Up => new Vector2(0, -1);
        public static Vector2 Down => new Vector2(0, 1);
        public static Vector2 Left => new Vector2(-1, 0);
        public static Vector2 Right => new Vector2(1, 0);

        public float Length() => 0f;
        public float LengthSquared() => 0f;
        public Vector2 Normalized() => default;
        public float Dot(Vector2 with) => 0f;
        public float Cross(Vector2 with) => 0f;
        public Vector2 Bounce(Vector2 normal) => default;
        public float DistanceTo(Vector2 to) => 0f;
        public float DistanceSquaredTo(Vector2 to) => 0f;
        public Vector2 Lerp(Vector2 to, float weight) => default;
        public Vector2 MoveToward(Vector2 to, float delta) => default;
        public Vector2 Clamp(Vector2 min, Vector2 max) => default;
        public Vector2 Abs() => default;
        public Vector2 Sign() => default;
        public float Angle() => 0f;
        public Vector2 Rotated(float angle) => default;
        public Vector2 DirectionTo(Vector2 to) => default;
        public Vector2 LimitLength(float length = 1.0f) => default;
        public Vector2 Slide(Vector2 normal) => default;
        public Vector2 Reflect(Vector2 normal) => default;
        public Vector2 Project(Vector2 onNormal) => default;
        public Vector2 Round() => default;
        public Vector2 Floor() => default;
        public Vector2 Ceil() => default;
        public Vector2 Snapped(Vector2 step) => default;
        public Vector2 Snapped(float step) => default;
        public Vector2 Max(Vector2 with) => default;
        public Vector2 Max(float with) => default;
        public Vector2 Min(Vector2 with) => default;
        public Vector2 Min(float with) => default;
        public Vector2 Clamp(float min, float max) => default;
        public Vector2 Inverse() => default;
        public bool IsNormalized() => false;
        public bool IsEqualApprox(Vector2 other) => false;
        public bool IsZeroApprox() => false;
        public float AngleTo(Vector2 to) => 0f;
        public float AngleToPoint(Vector2 to) => 0f;
        public Vector2 Orthogonal() => default;
        public float Aspect() => 0f;
        public static Vector2 FromAngle(float angle) => default;

        public static Vector2 operator +(Vector2 a, Vector2 b) => default;
        public static Vector2 operator -(Vector2 a, Vector2 b) => default;
        public static Vector2 operator -(Vector2 a) => default;
        public static Vector2 operator *(Vector2 a, float s) => default;
        public static Vector2 operator *(float s, Vector2 a) => default;
        public static Vector2 operator *(Vector2 a, Vector2 b) => default;
        public static Vector2 operator /(Vector2 a, float s) => default;
        public static Vector2 operator /(Vector2 a, Vector2 b) => default;
        public static bool operator ==(Vector2 a, Vector2 b) => a.X == b.X && a.Y == b.Y;
        public static bool operator !=(Vector2 a, Vector2 b) => !(a == b);
        public static bool operator <(Vector2 a, Vector2 b) => a.X != b.X ? a.X < b.X : a.Y < b.Y;
        public static bool operator >(Vector2 a, Vector2 b) => a.X != b.X ? a.X > b.X : a.Y > b.Y;
        public static bool operator <=(Vector2 a, Vector2 b) => a.X != b.X ? a.X < b.X : a.Y <= b.Y;
        public static bool operator >=(Vector2 a, Vector2 b) => a.X != b.X ? a.X > b.X : a.Y >= b.Y;
        public float this[int index] { get => default; set { } }
        public static Vector2 operator %(Vector2 a, float by) => default;
        public static Vector2 operator %(Vector2 a, Vector2 by) => default;
        public bool Equals(Vector2 other) => this == other;
        public override bool Equals(object obj) => obj is Vector2 o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Vector3 : IEquatable<Vector3>
    {
        public float X;
        public float Y;
        public float Z;

        public Vector3(float x, float y, float z) { X = x; Y = y; Z = z; }

        public static Vector3 Zero => new Vector3(0, 0, 0);
        public static Vector3 One => new Vector3(1, 1, 1);
        public static Vector3 Up => new Vector3(0, 1, 0);
        public static Vector3 Down => new Vector3(0, -1, 0);
        public static Vector3 Left => new Vector3(-1, 0, 0);
        public static Vector3 Right => new Vector3(1, 0, 0);
        public static Vector3 Forward => new Vector3(0, 0, -1);
        public static Vector3 Back => new Vector3(0, 0, 1);

        public float Length() => 0f;
        public float LengthSquared() => 0f;
        public Vector3 Normalized() => default;
        public float Dot(Vector3 with) => 0f;
        public Vector3 Cross(Vector3 with) => default;
        public Vector3 Bounce(Vector3 normal) => default;
        public float DistanceTo(Vector3 to) => 0f;
        public float DistanceSquaredTo(Vector3 to) => 0f;
        public Vector3 Lerp(Vector3 to, float weight) => default;
        public Vector3 MoveToward(Vector3 to, float delta) => default;
        public Vector3 Clamp(Vector3 min, Vector3 max) => default;
        public Vector3 Abs() => default;
        public Vector3 Sign() => default;
        public Vector3 Rotated(Vector3 axis, float angle) => default;
        public Vector3 DirectionTo(Vector3 to) => default;
        public Vector3 LimitLength(float length = 1.0f) => default;
        public Vector3 Slide(Vector3 normal) => default;
        public Vector3 Reflect(Vector3 normal) => default;
        public Vector3 Project(Vector3 onNormal) => default;
        public Vector3 Round() => default;
        public Vector3 Floor() => default;
        public Vector3 Ceil() => default;
        public Vector3 Snapped(Vector3 step) => default;
        public Vector3 Snapped(float step) => default;
        public Vector3 Max(Vector3 with) => default;
        public Vector3 Max(float with) => default;
        public Vector3 Min(Vector3 with) => default;
        public Vector3 Min(float with) => default;
        public Vector3 Clamp(float min, float max) => default;
        public Vector3 Inverse() => default;
        public bool IsNormalized() => false;
        public bool IsEqualApprox(Vector3 other) => false;
        public bool IsZeroApprox() => false;
        public float AngleTo(Vector3 to) => 0f;
        public float SignedAngleTo(Vector3 to, Vector3 axis) => 0f;

        public static Vector3 operator +(Vector3 a, Vector3 b) => default;
        public static Vector3 operator -(Vector3 a, Vector3 b) => default;
        public static Vector3 operator -(Vector3 a) => default;
        public static Vector3 operator *(Vector3 a, float s) => default;
        public static Vector3 operator *(float s, Vector3 a) => default;
        public static Vector3 operator *(Vector3 a, Vector3 b) => default;
        public static Vector3 operator /(Vector3 a, float s) => default;
        public static Vector3 operator /(Vector3 a, Vector3 b) => default;
        public static bool operator ==(Vector3 a, Vector3 b) => a.X == b.X && a.Y == b.Y && a.Z == b.Z;
        public static bool operator !=(Vector3 a, Vector3 b) => !(a == b);
        public static bool operator <(Vector3 a, Vector3 b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z < b.Z;
        public static bool operator >(Vector3 a, Vector3 b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z > b.Z;
        public static bool operator <=(Vector3 a, Vector3 b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z <= b.Z;
        public static bool operator >=(Vector3 a, Vector3 b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z >= b.Z;
        public float this[int index] { get => default; set { } }
        public static Vector3 operator %(Vector3 a, float by) => default;
        public static Vector3 operator %(Vector3 a, Vector3 by) => default;
        public bool Equals(Vector3 other) => this == other;
        public override bool Equals(object obj) => obj is Vector3 o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Vector4 : IEquatable<Vector4>
    {
        public float X, Y, Z, W;

        public Vector4(float x, float y, float z, float w) { X = x; Y = y; Z = z; W = w; }

        public static Vector4 Zero => new Vector4(0, 0, 0, 0);
        public static Vector4 One => new Vector4(1, 1, 1, 1);

        public float Length() => 0f;
        public float LengthSquared() => 0f;
        public Vector4 Normalized() => default;
        public float Dot(Vector4 with) => 0f;
        public Vector4 Lerp(Vector4 to, float weight) => default;

        public static Vector4 operator +(Vector4 a, Vector4 b) => default;
        public static Vector4 operator -(Vector4 a, Vector4 b) => default;
        public static Vector4 operator -(Vector4 a) => default;
        public static Vector4 operator *(Vector4 a, float s) => default;
        public static Vector4 operator *(float s, Vector4 a) => default;
        public static Vector4 operator /(Vector4 a, float s) => default;
        public static bool operator ==(Vector4 a, Vector4 b) => a.X == b.X && a.Y == b.Y && a.Z == b.Z && a.W == b.W;
        public static bool operator !=(Vector4 a, Vector4 b) => !(a == b);
        public static bool operator <(Vector4 a, Vector4 b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z != b.Z ? a.Z < b.Z : a.W < b.W;
        public static bool operator >(Vector4 a, Vector4 b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z != b.Z ? a.Z > b.Z : a.W > b.W;
        public static bool operator <=(Vector4 a, Vector4 b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z != b.Z ? a.Z < b.Z : a.W <= b.W;
        public static bool operator >=(Vector4 a, Vector4 b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z != b.Z ? a.Z > b.Z : a.W >= b.W;
        public float this[int index] { get => default; set { } }
        public static Vector4 operator %(Vector4 a, float by) => default;
        public static Vector4 operator %(Vector4 a, Vector4 by) => default;
        public bool Equals(Vector4 other) => this == other;
        public override bool Equals(object obj) => obj is Vector4 o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Vector2I : IEquatable<Vector2I>
    {
        public int X, Y;

        public Vector2I(int x, int y) { X = x; Y = y; }

        public static Vector2I Zero => new Vector2I(0, 0);
        public static Vector2I One => new Vector2I(1, 1);
        public static Vector2I Up => new Vector2I(0, -1);
        public static Vector2I Down => new Vector2I(0, 1);
        public static Vector2I Left => new Vector2I(-1, 0);
        public static Vector2I Right => new Vector2I(1, 0);

        public float Length() => 0f;
        public int LengthSquared() => 0;

        public static Vector2I operator +(Vector2I a, Vector2I b) => default;
        public static Vector2I operator -(Vector2I a, Vector2I b) => default;
        public static Vector2I operator -(Vector2I a) => default;
        public static Vector2I operator *(Vector2I a, int s) => default;
        public static Vector2I operator *(int s, Vector2I a) => default;
        public static bool operator ==(Vector2I a, Vector2I b) => a.X == b.X && a.Y == b.Y;
        public static bool operator !=(Vector2I a, Vector2I b) => !(a == b);
        public static bool operator <(Vector2I a, Vector2I b) => a.X != b.X ? a.X < b.X : a.Y < b.Y;
        public static bool operator >(Vector2I a, Vector2I b) => a.X != b.X ? a.X > b.X : a.Y > b.Y;
        public static bool operator <=(Vector2I a, Vector2I b) => a.X != b.X ? a.X < b.X : a.Y <= b.Y;
        public static bool operator >=(Vector2I a, Vector2I b) => a.X != b.X ? a.X > b.X : a.Y >= b.Y;
        public int this[int index] { get => default; set { } }
        public bool Equals(Vector2I other) => this == other;
        public override bool Equals(object obj) => obj is Vector2I o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Vector3I : IEquatable<Vector3I>
    {
        public int X, Y, Z;

        public Vector3I(int x, int y, int z) { X = x; Y = y; Z = z; }

        public static Vector3I Zero => new Vector3I(0, 0, 0);
        public static Vector3I One => new Vector3I(1, 1, 1);
        public static Vector3I Up => new Vector3I(0, 1, 0);
        public static Vector3I Down => new Vector3I(0, -1, 0);
        public static Vector3I Left => new Vector3I(-1, 0, 0);
        public static Vector3I Right => new Vector3I(1, 0, 0);
        public static Vector3I Forward => new Vector3I(0, 0, -1);
        public static Vector3I Back => new Vector3I(0, 0, 1);

        public float Length() => 0f;
        public int LengthSquared() => 0;

        public static Vector3I operator +(Vector3I a, Vector3I b) => default;
        public static Vector3I operator -(Vector3I a, Vector3I b) => default;
        public static Vector3I operator -(Vector3I a) => default;
        public static Vector3I operator *(Vector3I a, int s) => default;
        public static Vector3I operator *(int s, Vector3I a) => default;
        public static bool operator ==(Vector3I a, Vector3I b) => a.X == b.X && a.Y == b.Y && a.Z == b.Z;
        public static bool operator !=(Vector3I a, Vector3I b) => !(a == b);
        public static bool operator <(Vector3I a, Vector3I b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z < b.Z;
        public static bool operator >(Vector3I a, Vector3I b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z > b.Z;
        public static bool operator <=(Vector3I a, Vector3I b) => a.X != b.X ? a.X < b.X : a.Y != b.Y ? a.Y < b.Y : a.Z <= b.Z;
        public static bool operator >=(Vector3I a, Vector3I b) => a.X != b.X ? a.X > b.X : a.Y != b.Y ? a.Y > b.Y : a.Z >= b.Z;
        public int this[int index] { get => default; set { } }
        public bool Equals(Vector3I other) => this == other;
        public override bool Equals(object obj) => obj is Vector3I o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Quaternion : IEquatable<Quaternion>
    {
        public float X, Y, Z, W;

        public Quaternion(float x, float y, float z, float w) { X = x; Y = y; Z = z; W = w; }
        public Quaternion(Basis basis) { X = 0; Y = 0; Z = 0; W = 1; }
        public Quaternion(Vector3 axis, float angle) { X = 0; Y = 0; Z = 0; W = 1; }
        public Quaternion(Vector3 arcFrom, Vector3 arcTo) { X = 0; Y = 0; Z = 0; W = 1; }

        public static Quaternion Identity => new Quaternion(0, 0, 0, 1);

        public Quaternion Normalized() => default;
        public Quaternion Inverse() => default;
        public float Dot(Quaternion b) => 0f;
        public Quaternion Slerp(Quaternion to, float weight) => default;
        public Vector3 GetEuler(EulerOrder order = EulerOrder.Yxz) => default;
        public static Quaternion FromEuler(Vector3 euler) => default;

        public static Quaternion operator *(Quaternion a, Quaternion b) => default;
        public static Vector3 operator *(Quaternion a, Vector3 v) => default;
        public static bool operator ==(Quaternion a, Quaternion b) => a.X == b.X && a.Y == b.Y && a.Z == b.Z && a.W == b.W;
        public static bool operator !=(Quaternion a, Quaternion b) => !(a == b);
        public bool Equals(Quaternion other) => this == other;
        public override bool Equals(object obj) => obj is Quaternion o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public struct Basis
    {
        public Vector3 X;
        public Vector3 Y;
        public Vector3 Z;

        public Basis(Quaternion quaternion) { X = Vector3.Right; Y = Vector3.Up; Z = Vector3.Back; }
        public Basis(Vector3 axis, float angle) { X = Vector3.Right; Y = Vector3.Up; Z = Vector3.Back; }
        public Basis(Vector3 x, Vector3 y, Vector3 z) { X = x; Y = y; Z = z; }

        public static Basis Identity => new Basis(Vector3.Right, Vector3.Up, Vector3.Back);
        public Vector3 Scale => Vector3.One;

        public static Basis LookingAt(Vector3 target, Vector3? up = null, bool useModelFront = false) => default;
        public static Basis FromScale(Vector3 scale) => default;
        public Quaternion GetRotationQuaternion() => Quaternion.Identity;
        public Vector3 GetEuler(EulerOrder order = EulerOrder.Yxz) => default;
        public Basis Inverse() => default;
        public Basis Orthonormalized() => default;

        public static Vector3 operator *(Basis b, Vector3 v) => default;
        public static Basis operator *(Basis a, Basis b) => default;
    }

    public struct Transform3D
    {
        public Basis Basis;
        public Vector3 Origin;

        public Transform3D(Basis basis, Vector3 origin) { Basis = basis; Origin = origin; }
        public Transform3D(Projection projection) { Basis = Basis.Identity; Origin = Vector3.Zero; }

        public static Transform3D Identity => new Transform3D(Basis.Identity, Vector3.Zero);
        public Transform3D AffineInverse() => default;
        public Transform3D Translated(Vector3 offset) => new Transform3D(Basis, Origin + offset);
        public static Vector3 operator *(Transform3D t, Vector3 v) => default;
        public static Transform3D operator *(Transform3D a, Transform3D b) => default;
    }

    public struct Projection
    {
        public Vector4 X;
        public Vector4 Y;
        public Vector4 Z;
        public Vector4 W;

        public Projection(Vector4 x, Vector4 y, Vector4 z, Vector4 w) { X = x; Y = y; Z = z; W = w; }
        public Projection(Transform3D transform) { X = default; Y = default; Z = default; W = default; }
    }

    public struct Transform2D
    {
        public Vector2 X;
        public Vector2 Y;
        public Vector2 Origin;

        public Transform2D(float rotation, Vector2 position) { X = Vector2.Right; Y = Vector2.Down; Origin = position; }
        public Transform2D(float rotation, Vector2 scale, float skew, Vector2 position) { X = Vector2.Right; Y = Vector2.Down; Origin = position; }

        public static Transform2D Identity => new Transform2D(0f, Vector2.Zero);
        public Transform2D Translated(Vector2 offset) => new Transform2D(0f, Origin + offset);
        public float Rotation => 0f;
        public Vector2 Scale => Vector2.One;
    }

    public struct Color : IEquatable<Color>
    {
        public float R, G, B, A;

        public Color(float r, float g, float b, float a = 1f) { R = r; G = g; B = b; A = a; }
        public Color(Color c, float a = 1f) { R = c.R; G = c.G; B = c.B; A = a; }
        public Color(uint rgba) { R = G = B = A = 1f; }
        public Color(ulong rgba) { R = G = B = A = 1f; }
        public Color(string code) { R = G = B = A = 1f; }
        public Color(string code, float alpha) { R = G = B = 1f; A = alpha; }

        public static Color FromHtml(ReadOnlySpan<char> rgba) => default;
        public Color Lerp(Color to, float weight) => default;

        public static bool operator ==(Color a, Color b) => a.R == b.R && a.G == b.G && a.B == b.B && a.A == b.A;
        public static bool operator !=(Color a, Color b) => !(a == b);
        public bool Equals(Color other) => this == other;
        public override bool Equals(object obj) => obj is Color o && Equals(o);
        public override int GetHashCode() => 0;
    }

    public static class Colors
    {
        public static Color White => new Color(1, 1, 1, 1);
        public static Color Black => new Color(0, 0, 0, 1);
        public static Color Red => new Color(1, 0, 0, 1);
        public static Color Green => new Color(0, 1, 0, 1);
        public static Color Blue => new Color(0, 0, 1, 1);
        public static Color Yellow => new Color(1, 1, 0, 1);
        public static Color Cyan => new Color(0, 1, 1, 1);
        public static Color Magenta => new Color(1, 0, 1, 1);
        public static Color Gray => new Color(0.74509805f, 0.74509805f, 0.74509805f, 1);
        public static Color Orange => new Color(1, 0.64705884f, 0, 1);
        public static Color Transparent => new Color(1, 1, 1, 0);
    }

    public struct Rect2
    {
        public Vector2 Position;
        public Vector2 Size;

        public Rect2(Vector2 position, Vector2 size) { Position = position; Size = size; }
        public Rect2(Vector2 position, float width, float height) { Position = position; Size = new Vector2(width, height); }
        public Rect2(float x, float y, Vector2 size) { Position = new Vector2(x, y); Size = size; }
        public Rect2(float x, float y, float width, float height) { Position = new Vector2(x, y); Size = new Vector2(width, height); }
        public Vector2 End { get => Position + Size; set => Size = value - Position; }
        public Vector2 GetCenter() => Position + Size * 0.5f;
        public bool HasPoint(Vector2 point) => false;
    }

    public struct Rect2I
    {
        public Vector2I Position;
        public Vector2I Size;

        public Rect2I(Vector2I position, Vector2I size) { Position = position; Size = size; }
        public Rect2I(int x, int y, int width, int height) { Position = new Vector2I(x, y); Size = new Vector2I(width, height); }
        public Vector2I End { get => new Vector2I(Position.X + Size.X, Position.Y + Size.Y); set => Size = new Vector2I(value.X - Position.X, value.Y - Position.Y); }
        public int Area => Size.X * Size.Y;
        public Vector2I GetCenter() => default;
        public bool HasArea() => false;
        public bool HasPoint(Vector2I point) => false;
        public bool Intersects(Rect2I b) => false;
        public bool Encloses(Rect2I b) => false;
        public Rect2I Intersection(Rect2I b) => default;
        public Rect2I Merge(Rect2I b) => default;
        public Rect2I Expand(Vector2I to) => default;
        public Rect2I Grow(int by) => default;
        public Rect2I Abs() => default;
        public static bool operator ==(Rect2I a, Rect2I b) => a.Position == b.Position && a.Size == b.Size;
        public static bool operator !=(Rect2I a, Rect2I b) => !(a == b);
        public override bool Equals(object obj) => obj is Rect2I o && this == o;
        public override int GetHashCode() => 0;
    }

    public static class Mathf
    {
        public const float Pi = 3.1415927f;
        public const float Tau = 6.2831855f;
        public const float Inf = float.PositiveInfinity;

        public static float DegToRad(float deg) => 0f;
        public static float RadToDeg(float rad) => 0f;
        public static float Sin(float s) => 0f;
        public static float Cos(float s) => 0f;
        public static float Tan(float s) => 0f;
        public static float Asin(float s) => 0f;
        public static float Acos(float s) => 0f;
        public static float Atan(float s) => 0f;
        public static float Atan2(float y, float x) => 0f;
        public static float Sqrt(float s) => 0f;
        public static float Pow(float x, float y) => 0f;
        public static float Exp(float s) => 0f;
        public static float Log(float s) => 0f;
        public static float Abs(float s) => 0f;
        public static int Abs(int s) => 0;
        public static float Sign(float s) => 0f;
        public static int Sign(int s) => 0;
        public static float Floor(float s) => 0f;
        public static int FloorToInt(float s) => 0;
        public static float Ceil(float s) => 0f;
        public static int CeilToInt(float s) => 0;
        public static float Round(float s) => 0f;
        public static int RoundToInt(float s) => 0;
        public static float Min(float a, float b) => 0f;
        public static int Min(int a, int b) => 0;
        public static float Max(float a, float b) => 0f;
        public static int Max(int a, int b) => 0;
        public static float Clamp(float value, float min, float max) => 0f;
        public static int Clamp(int value, int min, int max) => 0;
        public static float Lerp(float from, float to, float weight) => 0f;
        public static float LerpAngle(float from, float to, float weight) => 0f;
        public static float InverseLerp(float from, float to, float weight) => 0f;
        public static float MoveToward(float from, float to, float delta) => 0f;
        public static float Remap(float value, float istart, float istop, float ostart, float ostop) => 0f;
        public static float Wrap(float value, float min, float max) => 0f;
        public static int Wrap(int value, int min, int max) => 0;
        public static bool IsEqualApprox(float a, float b) => false;
        public static bool IsZeroApprox(float s) => false;
        public static float SmoothStep(float from, float to, float weight) => 0f;
        public static float AngleDifference(float from, float to) => 0f;
        public static float RotateToward(float from, float to, float delta) => 0f;
        public static float PosMod(float a, float b) => 0f;
        public static int PosMod(int a, int b) => 0;
        public static float Snapped(float s, float step) => 0f;
        public static float PingPong(float value, float length) => 0f;
    }
}
