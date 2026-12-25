// A simulated class with a field of every form Unity serializes and the lowering gives a Purr type: the bake reads
// what Unity saved of each (Assets/Unit.prefab) into that type. Its three last fields are not the simulation's state:
// they stay in Unity's object.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;

namespace Game
{
    public enum Kind { None, First, Second = 5 }

    // Stored as a byte and as a ushort, which Unity writes a list of in bytes of that size
    public enum Small : byte { Low, Mid, High = 200 }
    public enum Wide : ushort { Near, Far = 40000 }

    // Members to combine: a field holds a number none of them has
    [Flags] public enum Sides { None = 0, Left = 1, Right = 2, Up = 4 }

    [Serializable]
    public struct Item
    {
        public int count;
        public Vector3 at;
    }

    // A struct holding a struct, a list and an enum
    [Serializable]
    public struct Crate
    {
        public Item first;
        public List<int> counts;
        public Kind kind;
    }

    public class Unit : SimulatedIdentity
    {
        public bool aBool;
        public int anInt;
        public long aLong;
        public float aFloat;
        public double aDouble;
        public double bigDouble;
        public double wholeDouble;
        public char aChar;
        public string aString;
        public string emptyString;
        public string multiLine;
        public string unicode;
        public string padded;
        public string longString;
        public string joined;
        public Kind anEnum;
        public Small aSmall;
        public Wide aWide;
        public Sides sides;
        public Vector2 aVector2;
        public Vector3 aVector3;
        public Vector4 aVector4;
        public Quaternion aQuaternion;
        public Color aColor;
        public float2 aFloat2;
        public float3 aFloat3;
        public float4 aFloat4;
        public int2 anInt2;
        public int3 anInt3;
        public int4 anInt4;
        public double2 aDouble2;
        public double3 aDouble3;
        public double4 aDouble4;
        public quaternion aMathQuaternion;
        public Vector2Int vector2Int;
        public Vector3Int vector3Int;
        public Rect area;
        public Matrix4x4 matrix;
        public float2x2 matrix2;
        public float3x3 matrix3;
        public float4x4 matrix4;
        public double2x2 doubleMatrix2;
        public Item aStruct;
        public Crate aCrate;
        public List<int> anIntList;
        [Length(3)] public int[] anIntArray;
        public List<Item> aStructList;
        public List<float> floats;
        public List<double> doubles;
        public List<string> strings;
        public List<Kind> enums;
        public List<Small> smalls;
        public List<Wide> wides;
        public List<Sides> manySides;
        public List<bool> bools;
        public List<byte> bytes;
        public List<long> longs;
        public List<char> chars;
        public List<int> emptyList;
        public List<Vector3> vectors;
        public List<float4x4> matrices;
        [SerializeField] int privateSerialized;
        [field: SerializeField] public int AutoProperty { get; set; }

        // What Unity saves nothing of: an entity is the simulation's own, and a set is no type Unity serializes
        public Entity anEntity;
        public HashSet<int> aSet;

        int hidden = 3;                 // Private: Unity saves none of it, and it starts as written here
        [Local] public int view;        // This machine's: Unity saves it, and it stays in Unity's object
        public Material skin;           // Unity's own object: no part of the component
    }
}
