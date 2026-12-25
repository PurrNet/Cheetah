// Stand-ins for the UnityEngine types game C# uses, so game C# compiles without Unity installed. Nothing runs them:
// the lowering reads only their signatures. Unity's math types (Mathf, the vectors, Quaternion, Color) are in
// UnityEngine.Math.cs, which `purr-cs --math-stand-in` writes from a Unity's own assembly.

using System;

namespace UnityEngine
{
    public struct Matrix4x4
    {
        public Vector4 column0;
        public Vector4 column1;
        public Vector4 column2;
        public Vector4 column3;

        public Matrix4x4(Vector4 column0, Vector4 column1, Vector4 column2, Vector4 column3)
        {
            this.column0 = column0;
            this.column1 = column1;
            this.column2 = column2;
            this.column3 = column3;
        }

        public static Matrix4x4 identity => new Matrix4x4(new Vector4(1, 0, 0, 0), new Vector4(0, 1, 0, 0), new Vector4(0, 0, 1, 0), new Vector4(0, 0, 0, 1));

        public Vector4 GetColumn(int index) => index == 0 ? column0 : index == 1 ? column1 : index == 2 ? column2 : column3;
        public static Matrix4x4 TRS(Vector3 position, Quaternion rotation, Vector3 scale) => default;
        public static Matrix4x4 Translate(Vector3 vector) => new Matrix4x4(new Vector4(1, 0, 0, 0), new Vector4(0, 1, 0, 0), new Vector4(0, 0, 1, 0), new Vector4(vector.x, vector.y, vector.z, 1));

        public static Matrix4x4 operator *(Matrix4x4 a, Matrix4x4 b) => default;
    }

    // UnityEngine.Rect: x and y from the top left in the GUI, as Purr's Rect's are.
    public struct Rect
    {
        public Rect(float x, float y, float width, float height)
        {
            this.x = x;
            this.y = y;
            this.width = width;
            this.height = height;
        }

        public Rect(Vector2 position, Vector2 size) : this(position.x, position.y, size.x, size.y) { }

        public static Rect MinMaxRect(float xmin, float ymin, float xmax, float ymax) => new Rect(xmin, ymin, xmax - xmin, ymax - ymin);

        public float x { get; set; }
        public float y { get; set; }
        public float width { get; set; }
        public float height { get; set; }

        public Vector2 position => new Vector2(x, y);
        public Vector2 size => new Vector2(width, height);
        public Vector2 center => new Vector2(x + width / 2, y + height / 2);
        public float xMin => x;
        public float yMin => y;
        public float xMax => x + width;
        public float yMax => y + height;

        public bool Contains(Vector2 point) => point.x >= xMin && point.x < xMax && point.y >= yMin && point.y < yMax;
        public bool Contains(Vector3 point) => Contains((Vector2)point);
    }

    // Unity's own objects, which a game made in Unity holds in [Local] fields and hands to its `extern` functions.
    public sealed class Mesh
    {
        public Vector3[] vertices { get; set; }
        public int[] triangles { get; set; }
        public Vector3[] normals { get; set; }
        public Vector2[] uv { get; set; }
        public void SetVertices(System.Collections.Generic.List<Vector3> inVertices) { }
        public void SetVertices(Vector3[] inVertices) { }
        public void SetNormals(System.Collections.Generic.List<Vector3> inNormals) { }
        public void SetUVs(int channel, System.Collections.Generic.List<Vector2> uvs) { }
        public void SetTriangles(System.Collections.Generic.List<int> triangles, int submesh) { }
        public void SetTriangles(int[] triangles, int submesh) { }
        public void RecalculateNormals() { }
        public void RecalculateBounds() { }
        public void Clear() { }
    }
    public sealed class Material { public Color color { get; set; } }
    public sealed class AudioClip { }
}
