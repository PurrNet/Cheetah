// More stand-ins for UnityEngine: the rest of the names UnityEngine and PurrNet.Cheetah.Api both had before the API's
// moved to PurrNet.Cheetah.Builtins (beside Time, Random and Debug in UnityEngine.More.cs and Transform in
// UnityEngine.Objects.cs), so a test can say each one as a Unity script with both usings does. Their signatures are
// Unity's, a few members each.

using System;

namespace UnityEngine
{
    public static class Application
    {
        public static bool isPlaying => false;
        public static bool isEditor => false;
        public static bool runInBackground { get; set; }
        public static int targetFrameRate { get; set; }
        public static string version => "";
        public static event System.Action quitting { add { } remove { } }
        public static void Quit() { }
        public static void Quit(int exitCode) { }
        public static void OpenURL(string url) { }
    }

    public sealed class Animation : Behaviour
    {
        public bool isPlaying => false;
        public bool Play() => false;
        public void Stop() { }
    }

    [AttributeUsage(AttributeTargets.Field, Inherited = true, AllowMultiple = false)]
    public abstract class PropertyAttribute : Attribute
    {
        public int order { get; set; }
    }

    [AttributeUsage(AttributeTargets.Field, Inherited = true, AllowMultiple = false)]
    public sealed class MinAttribute : PropertyAttribute
    {
        public readonly float min;
        public MinAttribute(float min) { this.min = min; }
    }

    public struct Pose
    {
        public Vector3 position;
        public Quaternion rotation;
        public Pose(Vector3 position, Quaternion rotation) { this.position = position; this.rotation = rotation; }
        public static Pose identity => new Pose(Vector3.zero, Quaternion.identity);
    }

    public static class Snapping
    {
        public static float Snap(float val, float snap) => val;
        public static Vector2 Snap(Vector2 val, Vector2 snap) => val;
    }

    public enum TouchPhase { Began, Moved, Stationary, Ended, Canceled }

    public enum TouchType { Direct, Indirect, Stylus }

    public struct Touch
    {
        public int fingerId { get; set; }
        public Vector2 position { get; set; }
        public Vector2 rawPosition { get; set; }
        public Vector2 deltaPosition { get; set; }
        public float deltaTime { get; set; }
        public int tapCount { get; set; }
        public TouchPhase phase { get; set; }
        public float pressure { get; set; }
        public float radius { get; set; }
        public TouchType type { get; set; }
    }
}
