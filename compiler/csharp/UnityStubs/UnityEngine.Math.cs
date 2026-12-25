// Written by `purr-cs --math-stand-in` from Unity 6000.6.3f1's own UnityEngine.CoreModule.dll, and not by hand
// (compiler/csharp/Cli/MathStandIn.cs): Unity's Mathf, Vector2, Vector3, Vector4, Vector2Int, Vector3Int, Quaternion
// and Color as that Unity declares them, every public member it hasn't marked obsolete, only its signature. The
// lowering's coverage test (`purr-cs --tests`, unity-math-coverage) goes through every one: each lowers to Purr or
// is refused with its reason. Written again from a newer Unity, that test fails for what the Unity added.
//
// Left out, each for a type in it that this stand-in has none of (a conversion to Unity.Mathematics' type is declared
// by that one's stand-in, compiler/csharp/MathematicsStubs):
//   Vector2.implicit operator Vector2(float2)
//   Vector2.implicit operator float2(Vector2)
//   Vector3.implicit operator Vector3(float3)
//   Vector3.implicit operator float3(Vector3)
//   Vector4.implicit operator float4(Vector4)
//   Vector4.implicit operator Vector4(float4)
//   Vector2Int.implicit operator Vector2Int(int2)
//   Vector2Int.implicit operator int2(Vector2Int)
//   Vector3Int.implicit operator Vector3Int(int3)
//   Vector3Int.implicit operator int3(Vector3Int)
//   Quaternion.implicit operator Quaternion(quaternion)
//   Quaternion.implicit operator quaternion(Quaternion)

using System;

namespace UnityEngine
{
    public partial struct Mathf
    {
        public const float PI = 3.1415927f;
        public const float Infinity = float.PositiveInfinity;
        public const float NegativeInfinity = float.NegativeInfinity;
        public const float Deg2Rad = 0.017453292f;
        public const float Rad2Deg = 57.29578f;
        public static readonly float Epsilon;
        public static float GammaToLinearSpace(float value) => default;
        public static float LinearToGammaSpace(float value) => default;
        public static Color CorrelatedColorTemperatureToRGB(float kelvin) => default;
        public static ushort FloatToHalf(float val) => default;
        public static float HalfToFloat(ushort val) => default;
        public static float PerlinNoise(float x, float y) => default;
        public static float PerlinNoise1D(float x) => default;
        public static float Sin(float f) => default;
        public static float Cos(float f) => default;
        public static float Tan(float f) => default;
        public static float Asin(float f) => default;
        public static float Acos(float f) => default;
        public static float Atan(float f) => default;
        public static float Atan2(float y, float x) => default;
        public static float Sqrt(float f) => default;
        public static float Abs(float f) => default;
        public static int Abs(int value) => default;
        public static float Min(float a, float b) => default;
        public static float Min(params float[] values) => default;
        public static int Min(int a, int b) => default;
        public static int Min(params int[] values) => default;
        public static float Max(float a, float b) => default;
        public static float Max(params float[] values) => default;
        public static int Max(int a, int b) => default;
        public static int Max(params int[] values) => default;
        public static float Pow(float f, float p) => default;
        public static float Exp(float power) => default;
        public static float Log(float f, float p) => default;
        public static float Log(float f) => default;
        public static float Log10(float f) => default;
        public static float Ceil(float f) => default;
        public static float Floor(float f) => default;
        public static float Round(float f) => default;
        public static int CeilToInt(float f) => default;
        public static int FloorToInt(float f) => default;
        public static int RoundToInt(float f) => default;
        public static float Sign(float f) => default;
        public static float Clamp(float value, float min, float max) => default;
        public static int Clamp(int value, int min, int max) => default;
        public static float Clamp01(float value) => default;
        public static float Lerp(float a, float b, float t) => default;
        public static float LerpUnclamped(float a, float b, float t) => default;
        public static float LerpAngle(float a, float b, float t) => default;
        public static float MoveTowards(float current, float target, float maxDelta) => default;
        public static float MoveTowardsAngle(float current, float target, float maxDelta) => default;
        public static float SmoothStep(float from, float to, float t) => default;
        public static float Gamma(float value, float absmax, float gamma) => default;
        public static bool Approximately(float a, float b) => default;
        public static float SmoothDamp(float current, float target, ref float currentVelocity, float smoothTime, float maxSpeed) => default;
        public static float SmoothDamp(float current, float target, ref float currentVelocity, float smoothTime) => default;
        public static float SmoothDamp(float current, float target, ref float currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public static float SmoothDampAngle(float current, float target, ref float currentVelocity, float smoothTime, float maxSpeed) => default;
        public static float SmoothDampAngle(float current, float target, ref float currentVelocity, float smoothTime) => default;
        public static float SmoothDampAngle(float current, float target, ref float currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public static float Repeat(float t, float length) => default;
        public static float PingPong(float t, float length) => default;
        public static float InverseLerp(float a, float b, float value) => default;
        public static float DeltaAngle(float current, float target) => default;
        public static int NextPowerOfTwo(int value) => default;
        public static int ClosestPowerOfTwo(int value) => default;
        public static bool IsPowerOfTwo(int value) => default;
    }

    public partial struct Vector2 : IEquatable<Vector2>, IFormattable
    {
        public float x;
        public float y;
        public const float kEpsilon = 1E-05f;
        public const float kEpsilonNormalSqrt = 1E-15f;
        public Vector2(float x, float y) { this = default; }
        public void Set(float newX, float newY) { }
        public static Vector2 Lerp(Vector2 a, Vector2 b, float t) => default;
        public static Vector2 Lerp(in Vector2 a, in Vector2 b, float t) => default;
        public static Vector2 LerpUnclamped(Vector2 a, Vector2 b, float t) => default;
        public static Vector2 LerpUnclamped(in Vector2 a, in Vector2 b, float t) => default;
        public static Vector2 MoveTowards(Vector2 current, Vector2 target, float maxDistanceDelta) => default;
        public static Vector2 MoveTowards(in Vector2 current, in Vector2 target, float maxDistanceDelta) => default;
        public static Vector2 Scale(Vector2 a, Vector2 b) => default;
        public static Vector2 Scale(in Vector2 a, in Vector2 b) => default;
        public void Scale(Vector2 scale) { }
        public void Scale(in Vector2 scale) { }
        public static Vector2 Normalize(Vector2 value) => default;
        public static Vector2 Normalize(in Vector2 value) => default;
        public void Normalize() { }
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public override int GetHashCode() => default;
        public override bool Equals(object other) => default;
        public bool Equals(Vector2 other) => default;
        public bool Equals(in Vector2 other) => default;
        public static Vector2 Reflect(Vector2 inDirection, Vector2 inNormal) => default;
        public static Vector2 Reflect(in Vector2 inDirection, in Vector2 inNormal) => default;
        public static Vector2 Perpendicular(Vector2 inDirection) => default;
        public static Vector2 Perpendicular(in Vector2 inDirection) => default;
        public static float Dot(Vector2 lhs, Vector2 rhs) => default;
        public static float Dot(in Vector2 lhs, in Vector2 rhs) => default;
        public static float Angle(Vector2 from, Vector2 to) => default;
        public static float Angle(in Vector2 from, in Vector2 to) => default;
        public static float SignedAngle(Vector2 from, Vector2 to) => default;
        public static float SignedAngle(in Vector2 from, in Vector2 to) => default;
        public static float Distance(Vector2 a, Vector2 b) => default;
        public static float Distance(in Vector2 a, in Vector2 b) => default;
        public static Vector2 ClampMagnitude(Vector2 vector, float maxLength) => default;
        public static Vector2 ClampMagnitude(in Vector2 vector, float maxLength) => default;
        public static float SqrMagnitude(Vector2 a) => default;
        public static float SqrMagnitude(in Vector2 a) => default;
        public float SqrMagnitude() => default;
        public static Vector2 Min(Vector2 lhs, Vector2 rhs) => default;
        public static Vector2 Min(in Vector2 lhs, in Vector2 rhs) => default;
        public static Vector2 Max(Vector2 lhs, Vector2 rhs) => default;
        public static Vector2 Max(in Vector2 lhs, in Vector2 rhs) => default;
        public static Vector2 SmoothDamp(Vector2 current, Vector2 target, ref Vector2 currentVelocity, float smoothTime, float maxSpeed) => default;
        public static Vector2 SmoothDamp(in Vector2 current, in Vector2 target, ref Vector2 currentVelocity, float smoothTime, float maxSpeed) => default;
        public static Vector2 SmoothDamp(Vector2 current, Vector2 target, ref Vector2 currentVelocity, float smoothTime) => default;
        public static Vector2 SmoothDamp(in Vector2 current, in Vector2 target, ref Vector2 currentVelocity, float smoothTime) => default;
        public static Vector2 SmoothDamp(Vector2 current, Vector2 target, ref Vector2 currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public static Vector2 SmoothDamp(in Vector2 current, in Vector2 target, ref Vector2 currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public static Vector2 operator +(Vector2 a, Vector2 b) => default;
        public static Vector2 operator -(Vector2 a, Vector2 b) => default;
        public static Vector2 operator *(Vector2 a, Vector2 b) => default;
        public static Vector2 operator /(Vector2 a, Vector2 b) => default;
        public static Vector2 operator -(Vector2 a) => default;
        public static Vector2 operator *(Vector2 a, float d) => default;
        public static Vector2 operator *(float d, Vector2 a) => default;
        public static Vector2 operator /(Vector2 a, float d) => default;
        public static bool operator ==(Vector2 lhs, Vector2 rhs) => default;
        public static bool operator !=(Vector2 lhs, Vector2 rhs) => default;
        public static implicit operator Vector2(Vector3 v) => default;
        public static implicit operator Vector3(Vector2 v) => default;
        public float this[int index] { get => default; set { } }
        public Vector2 normalized { get => default; }
        public float magnitude { get => default; }
        public float sqrMagnitude { get => default; }
        public static Vector2 zero { get => default; }
        public static Vector2 one { get => default; }
        public static Vector2 up { get => default; }
        public static Vector2 down { get => default; }
        public static Vector2 left { get => default; }
        public static Vector2 right { get => default; }
        public static Vector2 positiveInfinity { get => default; }
        public static Vector2 negativeInfinity { get => default; }
    }

    public partial struct Vector3 : IEquatable<Vector3>, IFormattable
    {
        public const float kEpsilon = 1E-05f;
        public const float kEpsilonNormalSqrt = 1E-15f;
        public float x;
        public float y;
        public float z;
        public static Vector3 Slerp(Vector3 a, Vector3 b, float t) => default;
        public static Vector3 Slerp(in Vector3 a, in Vector3 b, float t) => default;
        public static Vector3 SlerpUnclamped(Vector3 a, Vector3 b, float t) => default;
        public static Vector3 SlerpUnclamped(in Vector3 a, in Vector3 b, float t) => default;
        public static void OrthoNormalize(ref Vector3 normal, ref Vector3 tangent) { }
        public static void OrthoNormalize(ref Vector3 normal, ref Vector3 tangent, ref Vector3 binormal) { }
        public static Vector3 RotateTowards(Vector3 current, Vector3 target, float maxRadiansDelta, float maxMagnitudeDelta) => default;
        public static Vector3 RotateTowards(in Vector3 current, in Vector3 target, float maxRadiansDelta, float maxMagnitudeDelta) => default;
        public static Vector3 Lerp(Vector3 a, Vector3 b, float t) => default;
        public static Vector3 Lerp(in Vector3 a, in Vector3 b, float t) => default;
        public static Vector3 LerpUnclamped(Vector3 a, Vector3 b, float t) => default;
        public static Vector3 LerpUnclamped(in Vector3 a, in Vector3 b, float t) => default;
        public static Vector3 MoveTowards(Vector3 current, Vector3 target, float maxDistanceDelta) => default;
        public static Vector3 MoveTowards(in Vector3 current, in Vector3 target, float maxDistanceDelta) => default;
        public static Vector3 SmoothDamp(Vector3 current, Vector3 target, ref Vector3 currentVelocity, float smoothTime, float maxSpeed) => default;
        public static Vector3 SmoothDamp(in Vector3 current, in Vector3 target, ref Vector3 currentVelocity, float smoothTime, float maxSpeed) => default;
        public static Vector3 SmoothDamp(Vector3 current, Vector3 target, ref Vector3 currentVelocity, float smoothTime) => default;
        public static Vector3 SmoothDamp(in Vector3 current, in Vector3 target, ref Vector3 currentVelocity, float smoothTime) => default;
        public static Vector3 SmoothDamp(Vector3 current, Vector3 target, ref Vector3 currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public static Vector3 SmoothDamp(in Vector3 current, in Vector3 target, ref Vector3 currentVelocity, float smoothTime, float maxSpeed, float deltaTime) => default;
        public Vector3(float x, float y, float z) { this = default; }
        public Vector3(float x, float y) { this = default; }
        public void Set(float newX, float newY, float newZ) { }
        public static Vector3 Scale(Vector3 a, Vector3 b) => default;
        public static Vector3 Scale(in Vector3 a, in Vector3 b) => default;
        public void Scale(Vector3 scale) { }
        public void Scale(in Vector3 scale) { }
        public static Vector3 Cross(Vector3 lhs, Vector3 rhs) => default;
        public static Vector3 Cross(in Vector3 lhs, in Vector3 rhs) => default;
        public override int GetHashCode() => default;
        public override bool Equals(object other) => default;
        public bool Equals(Vector3 other) => default;
        public bool Equals(in Vector3 other) => default;
        public static Vector3 Reflect(Vector3 inDirection, Vector3 inNormal) => default;
        public static Vector3 Reflect(in Vector3 inDirection, in Vector3 inNormal) => default;
        public static Vector3 Normalize(Vector3 value) => default;
        public static Vector3 Normalize(in Vector3 value) => default;
        public void Normalize() { }
        public static float Dot(Vector3 lhs, Vector3 rhs) => default;
        public static float Dot(in Vector3 lhs, in Vector3 rhs) => default;
        public static Vector3 Project(Vector3 vector, Vector3 onNormal) => default;
        public static Vector3 Project(in Vector3 vector, in Vector3 onNormal) => default;
        public static Vector3 ProjectOnPlane(Vector3 vector, Vector3 planeNormal) => default;
        public static Vector3 ProjectOnPlane(in Vector3 vector, in Vector3 planeNormal) => default;
        public static float Angle(Vector3 from, Vector3 to) => default;
        public static float Angle(in Vector3 from, in Vector3 to) => default;
        public static float SignedAngle(Vector3 from, Vector3 to, Vector3 axis) => default;
        public static float SignedAngle(in Vector3 from, in Vector3 to, in Vector3 axis) => default;
        public static float Distance(Vector3 a, Vector3 b) => default;
        public static float Distance(in Vector3 a, in Vector3 b) => default;
        public static Vector3 ClampMagnitude(Vector3 vector, float maxLength) => default;
        public static Vector3 ClampMagnitude(in Vector3 vector, float maxLength) => default;
        public static float Magnitude(Vector3 vector) => default;
        public static float Magnitude(in Vector3 vector) => default;
        public static float SqrMagnitude(Vector3 vector) => default;
        public static float SqrMagnitude(in Vector3 vector) => default;
        public static Vector3 Min(Vector3 lhs, Vector3 rhs) => default;
        public static Vector3 Min(in Vector3 lhs, in Vector3 rhs) => default;
        public static Vector3 Max(Vector3 lhs, Vector3 rhs) => default;
        public static Vector3 Max(in Vector3 lhs, in Vector3 rhs) => default;
        public static Vector3 operator +(Vector3 a, Vector3 b) => default;
        public static Vector3 operator -(Vector3 a, Vector3 b) => default;
        public static Vector3 operator -(Vector3 a) => default;
        public static Vector3 operator *(Vector3 a, float d) => default;
        public static Vector3 operator *(float d, Vector3 a) => default;
        public static Vector3 operator /(Vector3 a, float d) => default;
        public static bool operator ==(Vector3 lhs, Vector3 rhs) => default;
        public static bool operator !=(Vector3 lhs, Vector3 rhs) => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public float this[int index] { get => default; set { } }
        public Vector3 normalized { get => default; }
        public float magnitude { get => default; }
        public float sqrMagnitude { get => default; }
        public static Vector3 zero { get => default; }
        public static Vector3 one { get => default; }
        public static Vector3 forward { get => default; }
        public static Vector3 back { get => default; }
        public static Vector3 up { get => default; }
        public static Vector3 down { get => default; }
        public static Vector3 left { get => default; }
        public static Vector3 right { get => default; }
        public static Vector3 positiveInfinity { get => default; }
        public static Vector3 negativeInfinity { get => default; }
    }

    public partial struct Vector4 : IEquatable<Vector4>, IFormattable
    {
        public const float kEpsilon = 1E-05f;
        public float x;
        public float y;
        public float z;
        public float w;
        public Vector4(float x, float y, float z, float w) { this = default; }
        public Vector4(float x, float y, float z) { this = default; }
        public Vector4(float x, float y) { this = default; }
        public void Set(float newX, float newY, float newZ, float newW) { }
        public static Vector4 Lerp(Vector4 a, Vector4 b, float t) => default;
        public static Vector4 Lerp(in Vector4 a, in Vector4 b, float t) => default;
        public static Vector4 LerpUnclamped(Vector4 a, Vector4 b, float t) => default;
        public static Vector4 LerpUnclamped(in Vector4 a, in Vector4 b, float t) => default;
        public static Vector4 MoveTowards(Vector4 current, Vector4 target, float maxDistanceDelta) => default;
        public static Vector4 MoveTowards(in Vector4 current, in Vector4 target, float maxDistanceDelta) => default;
        public static Vector4 Scale(Vector4 a, Vector4 b) => default;
        public static Vector4 Scale(in Vector4 a, in Vector4 b) => default;
        public void Scale(Vector4 scale) { }
        public void Scale(in Vector4 scale) { }
        public override int GetHashCode() => default;
        public override bool Equals(object other) => default;
        public bool Equals(Vector4 other) => default;
        public bool Equals(in Vector4 other) => default;
        public static Vector4 Normalize(Vector4 a) => default;
        public static Vector4 Normalize(in Vector4 a) => default;
        public void Normalize() { }
        public static float Dot(Vector4 a, Vector4 b) => default;
        public static float Dot(in Vector4 a, in Vector4 b) => default;
        public static Vector4 Project(Vector4 a, Vector4 b) => default;
        public static Vector4 Project(in Vector4 a, in Vector4 b) => default;
        public static float Distance(Vector4 a, Vector4 b) => default;
        public static float Distance(in Vector4 a, in Vector4 b) => default;
        public static float Magnitude(Vector4 a) => default;
        public static float Magnitude(in Vector4 a) => default;
        public static Vector4 Min(Vector4 lhs, Vector4 rhs) => default;
        public static Vector4 Min(in Vector4 lhs, in Vector4 rhs) => default;
        public static Vector4 Max(Vector4 lhs, Vector4 rhs) => default;
        public static Vector4 Max(in Vector4 lhs, in Vector4 rhs) => default;
        public static Vector4 operator +(Vector4 a, Vector4 b) => default;
        public static Vector4 operator -(Vector4 a, Vector4 b) => default;
        public static Vector4 operator -(Vector4 a) => default;
        public static Vector4 operator *(Vector4 a, float d) => default;
        public static Vector4 operator *(float d, Vector4 a) => default;
        public static Vector4 operator /(Vector4 a, float d) => default;
        public static bool operator ==(Vector4 lhs, Vector4 rhs) => default;
        public static bool operator !=(Vector4 lhs, Vector4 rhs) => default;
        public static implicit operator Vector4(Vector3 v) => default;
        public static implicit operator Vector3(Vector4 v) => default;
        public static implicit operator Vector4(Vector2 v) => default;
        public static implicit operator Vector2(Vector4 v) => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public static float SqrMagnitude(Vector4 a) => default;
        public static float SqrMagnitude(in Vector4 a) => default;
        public float SqrMagnitude() => default;
        public float this[int index] { get => default; set { } }
        public Vector4 normalized { get => default; }
        public float magnitude { get => default; }
        public float sqrMagnitude { get => default; }
        public static Vector4 zero { get => default; }
        public static Vector4 one { get => default; }
        public static Vector4 positiveInfinity { get => default; }
        public static Vector4 negativeInfinity { get => default; }
    }

    public partial struct Vector2Int : IEquatable<Vector2Int>, IFormattable
    {
        public Vector2Int(int x, int y) { this = default; }
        public void Set(int x, int y) { }
        public static float Distance(Vector2Int a, Vector2Int b) => default;
        public static float Distance(in Vector2Int a, in Vector2Int b) => default;
        public static Vector2Int Min(Vector2Int lhs, Vector2Int rhs) => default;
        public static Vector2Int Min(in Vector2Int lhs, in Vector2Int rhs) => default;
        public static Vector2Int Max(Vector2Int lhs, Vector2Int rhs) => default;
        public static Vector2Int Max(in Vector2Int lhs, in Vector2Int rhs) => default;
        public static Vector2Int Scale(Vector2Int a, Vector2Int b) => default;
        public static Vector2Int Scale(in Vector2Int a, in Vector2Int b) => default;
        public void Scale(Vector2Int scale) { }
        public void Scale(in Vector2Int scale) { }
        public void Clamp(Vector2Int min, Vector2Int max) { }
        public void Clamp(in Vector2Int min, in Vector2Int max) { }
        public static implicit operator Vector2(Vector2Int v) => default;
        public static explicit operator Vector3Int(Vector2Int v) => default;
        public static Vector2Int FloorToInt(Vector2 v) => default;
        public static Vector2Int FloorToInt(in Vector2 v) => default;
        public static Vector2Int CeilToInt(Vector2 v) => default;
        public static Vector2Int CeilToInt(in Vector2 v) => default;
        public static Vector2Int RoundToInt(Vector2 v) => default;
        public static Vector2Int RoundToInt(in Vector2 v) => default;
        public static Vector2Int operator -(Vector2Int v) => default;
        public static Vector2Int operator +(Vector2Int a, Vector2Int b) => default;
        public static Vector2Int operator -(Vector2Int a, Vector2Int b) => default;
        public static Vector2Int operator *(Vector2Int a, Vector2Int b) => default;
        public static Vector2Int operator *(int a, Vector2Int b) => default;
        public static Vector2Int operator *(Vector2Int a, int b) => default;
        public static Vector2Int operator /(Vector2Int a, int b) => default;
        public static bool operator ==(Vector2Int lhs, Vector2Int rhs) => default;
        public static bool operator !=(Vector2Int lhs, Vector2Int rhs) => default;
        public override bool Equals(object other) => default;
        public bool Equals(Vector2Int other) => default;
        public bool Equals(in Vector2Int other) => default;
        public override int GetHashCode() => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public int x { get => default; set { } }
        public int y { get => default; set { } }
        public int this[int index] { get => default; set { } }
        public float magnitude { get => default; }
        public int sqrMagnitude { get => default; }
        public static Vector2Int zero { get => default; }
        public static Vector2Int one { get => default; }
        public static Vector2Int up { get => default; }
        public static Vector2Int down { get => default; }
        public static Vector2Int left { get => default; }
        public static Vector2Int right { get => default; }
    }

    public partial struct Vector3Int : IEquatable<Vector3Int>, IFormattable
    {
        public Vector3Int(int x, int y) { this = default; }
        public Vector3Int(int x, int y, int z) { this = default; }
        public void Set(int x, int y, int z) { }
        public static float Distance(Vector3Int a, Vector3Int b) => default;
        public static float Distance(in Vector3Int a, in Vector3Int b) => default;
        public static Vector3Int Min(Vector3Int lhs, Vector3Int rhs) => default;
        public static Vector3Int Min(in Vector3Int lhs, in Vector3Int rhs) => default;
        public static Vector3Int Max(Vector3Int lhs, Vector3Int rhs) => default;
        public static Vector3Int Max(in Vector3Int lhs, in Vector3Int rhs) => default;
        public static Vector3Int Scale(Vector3Int a, Vector3Int b) => default;
        public static Vector3Int Scale(in Vector3Int a, in Vector3Int b) => default;
        public void Scale(Vector3Int scale) { }
        public void Scale(in Vector3Int scale) { }
        public void Clamp(Vector3Int min, Vector3Int max) { }
        public void Clamp(in Vector3Int min, in Vector3Int max) { }
        public static implicit operator Vector3(Vector3Int v) => default;
        public static explicit operator Vector2Int(Vector3Int v) => default;
        public static Vector3Int FloorToInt(Vector3 v) => default;
        public static Vector3Int FloorToInt(in Vector3 v) => default;
        public static Vector3Int CeilToInt(Vector3 v) => default;
        public static Vector3Int CeilToInt(in Vector3 v) => default;
        public static Vector3Int RoundToInt(Vector3 v) => default;
        public static Vector3Int RoundToInt(in Vector3 v) => default;
        public static Vector3Int operator +(Vector3Int a, Vector3Int b) => default;
        public static Vector3Int operator -(Vector3Int a, Vector3Int b) => default;
        public static Vector3Int operator *(Vector3Int a, Vector3Int b) => default;
        public static Vector3Int operator -(Vector3Int a) => default;
        public static Vector3Int operator *(Vector3Int a, int b) => default;
        public static Vector3Int operator *(int a, Vector3Int b) => default;
        public static Vector3Int operator /(Vector3Int a, int b) => default;
        public static bool operator ==(Vector3Int lhs, Vector3Int rhs) => default;
        public static bool operator !=(Vector3Int lhs, Vector3Int rhs) => default;
        public override bool Equals(object other) => default;
        public bool Equals(Vector3Int other) => default;
        public bool Equals(in Vector3Int other) => default;
        public override int GetHashCode() => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public int x { get => default; set { } }
        public int y { get => default; set { } }
        public int z { get => default; set { } }
        public int this[int index] { get => default; set { } }
        public float magnitude { get => default; }
        public int sqrMagnitude { get => default; }
        public static Vector3Int zero { get => default; }
        public static Vector3Int one { get => default; }
        public static Vector3Int up { get => default; }
        public static Vector3Int down { get => default; }
        public static Vector3Int left { get => default; }
        public static Vector3Int right { get => default; }
        public static Vector3Int forward { get => default; }
        public static Vector3Int back { get => default; }
    }

    public partial struct Quaternion : IEquatable<Quaternion>, IFormattable
    {
        public float x;
        public float y;
        public float z;
        public float w;
        public const float kEpsilon = 1E-06f;
        public static Quaternion FromToRotation(Vector3 fromDirection, Vector3 toDirection) => default;
        public static Quaternion FromToRotation(in Vector3 fromDirection, in Vector3 toDirection) => default;
        public static Quaternion Inverse(Quaternion rotation) => default;
        public static Quaternion Inverse(in Quaternion rotation) => default;
        public static Quaternion Slerp(Quaternion a, Quaternion b, float t) => default;
        public static Quaternion SlerpUnclamped(Quaternion a, Quaternion b, float t) => default;
        public static Quaternion Lerp(Quaternion a, Quaternion b, float t) => default;
        public static Quaternion LerpUnclamped(Quaternion a, Quaternion b, float t) => default;
        public static Quaternion Slerp(in Quaternion a, in Quaternion b, float t) => default;
        public static Quaternion SlerpUnclamped(in Quaternion a, in Quaternion b, float t) => default;
        public static Quaternion Lerp(in Quaternion a, in Quaternion b, float t) => default;
        public static Quaternion LerpUnclamped(in Quaternion a, in Quaternion b, float t) => default;
        public static Quaternion AngleAxis(float angle, Vector3 axis) => default;
        public static Quaternion AngleAxis(float angle, in Vector3 axis) => default;
        public static Quaternion LookRotation(Vector3 forward, Vector3 upwards) => default;
        public static Quaternion LookRotation(in Vector3 forward, in Vector3 upwards) => default;
        public static Quaternion LookRotation(Vector3 forward) => default;
        public static Quaternion LookRotation(in Vector3 forward) => default;
        public Quaternion(float x, float y, float z, float w) { this = default; }
        public void Set(float newX, float newY, float newZ, float newW) { }
        public static Quaternion operator *(Quaternion lhs, Quaternion rhs) => default;
        public static Vector3 operator *(Quaternion rotation, Vector3 point) => default;
        public static bool operator ==(Quaternion lhs, Quaternion rhs) => default;
        public static bool operator !=(Quaternion lhs, Quaternion rhs) => default;
        public static float Dot(Quaternion a, Quaternion b) => default;
        public static float Dot(in Quaternion a, in Quaternion b) => default;
        public void SetLookRotation(Vector3 view) { }
        public void SetLookRotation(in Vector3 view) { }
        public void SetLookRotation(Vector3 view, Vector3 up) { }
        public void SetLookRotation(in Vector3 view, in Vector3 up) { }
        public static float Angle(Quaternion a, Quaternion b) => default;
        public static float Angle(in Quaternion a, in Quaternion b) => default;
        public static Quaternion Euler(float x, float y, float z) => default;
        public static Quaternion Euler(Vector3 euler) => default;
        public static Quaternion Euler(in Vector3 euler) => default;
        public void ToAngleAxis(out float angle, out Vector3 axis) { angle = default; axis = default; }
        public void SetFromToRotation(Vector3 fromDirection, Vector3 toDirection) { }
        public void SetFromToRotation(in Vector3 fromDirection, in Vector3 toDirection) { }
        public static Quaternion RotateTowards(Quaternion from, Quaternion to, float maxDegreesDelta) => default;
        public static Quaternion RotateTowards(in Quaternion from, in Quaternion to, float maxDegreesDelta) => default;
        public static Quaternion Normalize(Quaternion q) => default;
        public static Quaternion Normalize(in Quaternion q) => default;
        public void Normalize() { }
        public override int GetHashCode() => default;
        public override bool Equals(object other) => default;
        public bool Equals(Quaternion other) => default;
        public bool Equals(in Quaternion other) => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public float this[int index] { get => default; set { } }
        public static Quaternion identity { get => default; }
        public Vector3 eulerAngles { get => default; set { } }
        public Quaternion normalized { get => default; }
    }

    public partial struct Color : IEquatable<Color>, IFormattable
    {
        public float r;
        public float g;
        public float b;
        public float a;
        public Color(float r, float g, float b, float a) { this = default; }
        public Color(float r, float g, float b) { this = default; }
        public override string ToString() => default;
        public string ToString(string format) => default;
        public string ToString(string format, IFormatProvider formatProvider) => default;
        public override int GetHashCode() => default;
        public override bool Equals(object other) => default;
        public bool Equals(Color other) => default;
        public bool Equals(in Color other) => default;
        public static Color operator +(Color a, Color b) => default;
        public static Color operator -(Color a, Color b) => default;
        public static Color operator *(Color a, Color b) => default;
        public static Color operator *(Color a, Vector4 b) => default;
        public static Color operator *(Color a, float b) => default;
        public static Color operator *(float b, Color a) => default;
        public static Color operator /(Color a, float b) => default;
        public static bool operator ==(Color lhs, Color rhs) => default;
        public static bool operator !=(Color lhs, Color rhs) => default;
        public static Color Lerp(Color a, Color b, float t) => default;
        public static Color Lerp(in Color a, in Color b, float t) => default;
        public static Color LerpUnclamped(Color a, Color b, float t) => default;
        public static Color LerpUnclamped(in Color a, in Color b, float t) => default;
        public static implicit operator Vector4(Color c) => default;
        public static implicit operator Color(Vector4 v) => default;
        public static void RGBToHSV(Color rgbColor, out float H, out float S, out float V) { H = default; S = default; V = default; }
        public static void RGBToHSV(in Color rgbColor, out float H, out float S, out float V) { H = default; S = default; V = default; }
        public static Color HSVToRGB(float H, float S, float V) => default;
        public static Color HSVToRGB(float H, float S, float V, bool hdr) => default;
        public float grayscale { get => default; }
        public Color linear { get => default; }
        public Color gamma { get => default; }
        public float maxColorComponent { get => default; }
        public float this[int index] { get => default; set { } }
        public static Color aliceBlue { get => default; }
        public static Color antiqueWhite { get => default; }
        public static Color aquamarine { get => default; }
        public static Color azure { get => default; }
        public static Color beige { get => default; }
        public static Color bisque { get => default; }
        public static Color black { get => default; }
        public static Color blanchedAlmond { get => default; }
        public static Color blue { get => default; }
        public static Color blueViolet { get => default; }
        public static Color brown { get => default; }
        public static Color burlywood { get => default; }
        public static Color cadetBlue { get => default; }
        public static Color chartreuse { get => default; }
        public static Color chocolate { get => default; }
        public static Color clear { get => default; }
        public static Color coral { get => default; }
        public static Color cornflowerBlue { get => default; }
        public static Color cornsilk { get => default; }
        public static Color crimson { get => default; }
        public static Color cyan { get => default; }
        public static Color darkBlue { get => default; }
        public static Color darkCyan { get => default; }
        public static Color darkGoldenRod { get => default; }
        public static Color darkGray { get => default; }
        public static Color darkGreen { get => default; }
        public static Color darkKhaki { get => default; }
        public static Color darkMagenta { get => default; }
        public static Color darkOliveGreen { get => default; }
        public static Color darkOrange { get => default; }
        public static Color darkOrchid { get => default; }
        public static Color darkRed { get => default; }
        public static Color darkSalmon { get => default; }
        public static Color darkSeaGreen { get => default; }
        public static Color darkSlateBlue { get => default; }
        public static Color darkSlateGray { get => default; }
        public static Color darkTurquoise { get => default; }
        public static Color darkViolet { get => default; }
        public static Color deepPink { get => default; }
        public static Color deepSkyBlue { get => default; }
        public static Color dimGray { get => default; }
        public static Color dodgerBlue { get => default; }
        public static Color firebrick { get => default; }
        public static Color floralWhite { get => default; }
        public static Color forestGreen { get => default; }
        public static Color gainsboro { get => default; }
        public static Color ghostWhite { get => default; }
        public static Color gold { get => default; }
        public static Color goldenRod { get => default; }
        public static Color gray { get => default; }
        public static Color grey { get => default; }
        public static Color gray1 { get => default; }
        public static Color gray2 { get => default; }
        public static Color gray3 { get => default; }
        public static Color gray4 { get => default; }
        public static Color gray5 { get => default; }
        public static Color gray6 { get => default; }
        public static Color gray7 { get => default; }
        public static Color gray8 { get => default; }
        public static Color gray9 { get => default; }
        public static Color green { get => default; }
        public static Color greenYellow { get => default; }
        public static Color honeydew { get => default; }
        public static Color hotPink { get => default; }
        public static Color indianRed { get => default; }
        public static Color indigo { get => default; }
        public static Color ivory { get => default; }
        public static Color khaki { get => default; }
        public static Color lavender { get => default; }
        public static Color lavenderBlush { get => default; }
        public static Color lawnGreen { get => default; }
        public static Color lemonChiffon { get => default; }
        public static Color lightBlue { get => default; }
        public static Color lightCoral { get => default; }
        public static Color lightCyan { get => default; }
        public static Color lightGoldenRod { get => default; }
        public static Color lightGoldenRodYellow { get => default; }
        public static Color lightGray { get => default; }
        public static Color lightGreen { get => default; }
        public static Color lightPink { get => default; }
        public static Color lightSalmon { get => default; }
        public static Color lightSeaGreen { get => default; }
        public static Color lightSkyBlue { get => default; }
        public static Color lightSlateBlue { get => default; }
        public static Color lightSlateGray { get => default; }
        public static Color lightSteelBlue { get => default; }
        public static Color lightYellow { get => default; }
        public static Color limeGreen { get => default; }
        public static Color linen { get => default; }
        public static Color magenta { get => default; }
        public static Color maroon { get => default; }
        public static Color mediumAquamarine { get => default; }
        public static Color mediumBlue { get => default; }
        public static Color mediumOrchid { get => default; }
        public static Color mediumPurple { get => default; }
        public static Color mediumSeaGreen { get => default; }
        public static Color mediumSlateBlue { get => default; }
        public static Color mediumSpringGreen { get => default; }
        public static Color mediumTurquoise { get => default; }
        public static Color mediumVioletRed { get => default; }
        public static Color midnightBlue { get => default; }
        public static Color mintCream { get => default; }
        public static Color mistyRose { get => default; }
        public static Color moccasin { get => default; }
        public static Color navajoWhite { get => default; }
        public static Color navyBlue { get => default; }
        public static Color oldLace { get => default; }
        public static Color olive { get => default; }
        public static Color oliveDrab { get => default; }
        public static Color orange { get => default; }
        public static Color orangeRed { get => default; }
        public static Color orchid { get => default; }
        public static Color paleGoldenRod { get => default; }
        public static Color paleGreen { get => default; }
        public static Color paleTurquoise { get => default; }
        public static Color paleVioletRed { get => default; }
        public static Color papayaWhip { get => default; }
        public static Color peachPuff { get => default; }
        public static Color peru { get => default; }
        public static Color pink { get => default; }
        public static Color plum { get => default; }
        public static Color powderBlue { get => default; }
        public static Color purple { get => default; }
        public static Color rebeccaPurple { get => default; }
        public static Color red { get => default; }
        public static Color rosyBrown { get => default; }
        public static Color royalBlue { get => default; }
        public static Color saddleBrown { get => default; }
        public static Color salmon { get => default; }
        public static Color sandyBrown { get => default; }
        public static Color seaGreen { get => default; }
        public static Color seashell { get => default; }
        public static Color sienna { get => default; }
        public static Color silver { get => default; }
        public static Color skyBlue { get => default; }
        public static Color slateBlue { get => default; }
        public static Color slateGray { get => default; }
        public static Color snow { get => default; }
        public static Color softRed { get => default; }
        public static Color softBlue { get => default; }
        public static Color softGreen { get => default; }
        public static Color softYellow { get => default; }
        public static Color springGreen { get => default; }
        public static Color steelBlue { get => default; }
        public static Color tan { get => default; }
        public static Color teal { get => default; }
        public static Color thistle { get => default; }
        public static Color tomato { get => default; }
        public static Color turquoise { get => default; }
        public static Color violet { get => default; }
        public static Color violetRed { get => default; }
        public static Color wheat { get => default; }
        public static Color white { get => default; }
        public static Color whiteSmoke { get => default; }
        public static Color yellow { get => default; }
        public static Color yellowGreen { get => default; }
        public static Color yellowNice { get => default; }
    }
}
