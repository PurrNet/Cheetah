// More stand-ins for UnityEngine, beside UnityEngine.cs: the frame's clock and the Console.

namespace UnityEngine
{
    public static class Time
    {
        public static float deltaTime => 0;
        public static float unscaledDeltaTime => 0;
        public static float fixedDeltaTime => 0;
        public static float time => 0;
        public static float fixedTime => 0;
        public static float timeScale { get; set; }
        public static int frameCount => 0;
        public static float realtimeSinceStartup => 0;
        public static float unscaledTime => 0;
        public static float timeSinceLevelLoad => 0;
    }

    public static class Random
    {
        public static int Range(int minInclusive, int maxExclusive) => minInclusive;
        public static float Range(float minInclusive, float maxInclusive) => minInclusive;
        public static float value => 0;
        public static Vector2 insideUnitCircle => default;
        public static Vector3 insideUnitSphere => default;
        public static Vector3 onUnitSphere => default;
        public static Quaternion rotation => default;
        public static Quaternion rotationUniform => default;
        public static void InitState(int seed) { }
    }

    // Unity's MeshCollider, by hand (UnityEngine.Physics.cs's stand-ins have none yet): its mesh, which simulated code
    // is refused (Lowerer.Unity.Physics.Queries.cs, PhysicsMember)
    // The kinds of collider code asks an object for and keeps in a field
    public class BoxCollider : Collider { }
    public class SphereCollider : Collider { }
    public class CapsuleCollider : Collider { }
    public class TerrainCollider : Collider { }
    public class MeshCollider : Collider
    {
        public Mesh sharedMesh { get; set; }
        public bool convex { get; set; }
    }

    // What a view hands a mesh it built (a worker's chunk): Unity's own, never the match's
    public class MeshFilter : Component
    {
        public Mesh mesh { get; set; }
        public Mesh sharedMesh { get; set; }
    }

    // Drawing many of a mesh at once, as plain code draws entities with no GameObject: this machine's alone
    public struct RenderParams
    {
        public RenderParams(Material mat) { material = mat; }
        public Material material;
    }

    public static class Graphics
    {
        public static void RenderMeshInstanced(RenderParams rparams, Mesh mesh, int submeshIndex, Matrix4x4[] instanceData, int instanceCount = -1, int startInstance = 0) { }
    }

    // Unity's immediate-mode GUI, which a debug menu draws in OnGUI: this machine's alone
    public sealed class GUILayoutOption { }

    public static class GUILayout
    {
        public static bool Button(string text, params GUILayoutOption[] options) => false;
        public static void Label(string text, params GUILayoutOption[] options) { }
        public static bool Toggle(bool value, string text, params GUILayoutOption[] options) => value;
        public static string TextField(string text, params GUILayoutOption[] options) => text;
    }

    public static class Debug
    {
        public static void Log(object message) { }
        public static void LogWarning(object message) { }
        public static void LogError(object message) { }
        public static void LogException(System.Exception exception) { }
        public static void LogException(System.Exception exception, Object context) { }

        // The forms handed the object a line is about, and the ones written with a format
        public static void Log(object message, Object context) { }
        public static void LogWarning(object message, Object context) { }
        public static void LogError(object message, Object context) { }
        public static void LogFormat(string format, params object[] args) { }
        public static void LogFormat(Object context, string format, params object[] args) { }
        public static void LogWarningFormat(string format, params object[] args) { }
        public static void LogWarningFormat(Object context, string format, params object[] args) { }
        public static void LogErrorFormat(string format, params object[] args) { }
        public static void LogErrorFormat(Object context, string format, params object[] args) { }

        // Lines drawn in the Scene view, this machine's alone
        public static void DrawLine(Vector3 start, Vector3 end) { }
        public static void DrawLine(Vector3 start, Vector3 end, Color color) { }
        public static void DrawLine(Vector3 start, Vector3 end, Color color, float duration) { }
        public static void DrawRay(Vector3 start, Vector3 dir) { }
        public static void DrawRay(Vector3 start, Vector3 dir, Color color) { }
        public static void DrawRay(Vector3 start, Vector3 dir, Color color, float duration) { }
    }
}
