// Stand-in for Unity's Gizmos: what OnDrawGizmos draws in the Scene view, which Unity calls in the editor alone. The
// simulation runs none of it (OnDrawGizmos is a message of Unity's own, left to Unity); a game's script calls it, so
// the script compiles here as it does in Unity. Signatures as Unity 6000.0 has them.

namespace UnityEngine
{
    public static class Gizmos
    {
        public static Color color { get; set; }
        public static Matrix4x4 matrix { get; set; }
        public static void DrawLine(Vector3 from, Vector3 to) { }
        public static void DrawRay(Vector3 from, Vector3 direction) { }
        public static void DrawRay(Ray r) { }
        public static void DrawSphere(Vector3 center, float radius) { }
        public static void DrawWireSphere(Vector3 center, float radius) { }
        public static void DrawCube(Vector3 center, Vector3 size) { }
        public static void DrawWireCube(Vector3 center, Vector3 size) { }
        public static void DrawIcon(Vector3 center, string name) { }
        public static void DrawIcon(Vector3 center, string name, bool allowScaling) { }
    }
}
