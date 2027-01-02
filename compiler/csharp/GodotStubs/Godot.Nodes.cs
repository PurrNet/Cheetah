// Minimal stand-ins for Godot 4 .NET nodes, physics, input, scenes, and presentation classes.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace Godot
{
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
    public sealed class ExportAttribute : Attribute
    {
        public ExportAttribute(PropertyHint hint = PropertyHint.None, string hintString = "") { }
    }

    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
    public sealed class ExportGroupAttribute : Attribute
    {
        public ExportGroupAttribute(string name, string prefix = "") { }
    }

    public enum PropertyHint : long { None = 0, Range = 1, Layers3DNavigation = 14, LayersAvoidance = 37 }

    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
    public sealed class ExportSubgroupAttribute : Attribute
    {
        public ExportSubgroupAttribute(string name, string prefix = "") { }
    }

    [AttributeUsage(AttributeTargets.Class)]
    public sealed class GlobalClassAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Class)]
    public sealed class IconAttribute : Attribute
    {
        public string Path { get; }
        public IconAttribute(string path) => Path = path;
    }

    [AttributeUsage(AttributeTargets.Delegate)]
    public sealed class SignalAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public sealed class RpcAttribute : Attribute
    {
        public RpcAttribute(MultiplayerApi.RpcMode mode = MultiplayerApi.RpcMode.Authority) { }
        public bool CallLocal { get; set; }
    }

    public class MultiplayerApi
    {
        public enum RpcMode { Disabled = 0, AnyPeer = 1, Authority = 2 }
        public MultiplayerPeer MultiplayerPeer { get; set; }
        public int GetRemoteSenderId() => 0;
        public bool IsServer() => true;
    }

    public class MultiplayerPeer : RefCounted { }

    public sealed class StringName
    {
        readonly string value;
        public StringName(string s) => value = s ?? "";
        public static implicit operator StringName(string s) => new StringName(s);
        public static implicit operator string(StringName s) => s?.value ?? "";
        public override string ToString() => value;
    }

    public sealed class NodePath
    {
        readonly string value;
        public NodePath(string s) => value = s ?? "";
        public static implicit operator NodePath(string s) => new NodePath(s);
        public override string ToString() => value;
    }

    public struct Variant : IDisposable
    {
        public void Dispose() { }
        readonly object value;
        Variant(object v) => value = v;
        public static implicit operator Variant(int v) => new Variant(v);
        public static implicit operator Variant(long v) => new Variant(v);
        public static implicit operator Variant(float v) => new Variant(v);
        public static implicit operator Variant(double v) => new Variant(v);
        public static implicit operator Variant(bool v) => new Variant(v);
        public static implicit operator Variant(string v) => new Variant(v);
        public static implicit operator Variant(StringName v) => new Variant(v);
        public static implicit operator Variant(Vector2 v) => new Variant(v);
        public static implicit operator Variant(Vector3 v) => new Variant(v);
        public static implicit operator Variant(Quaternion v) => new Variant(v);
        public static implicit operator Variant(Color v) => new Variant(v);
        public static implicit operator Variant(GodotObject v) => new Variant(v);
        public static implicit operator Variant(Collections.Dictionary v) => new Variant(v);
        public static implicit operator Variant(Collections.Array v) => new Variant(v);
        public static implicit operator Variant(Collections.Array<Variant> v) => new Variant(v);
        public static implicit operator Variant(Vector4 v) => new Variant(v);
        public static implicit operator Variant(Rect2 v) => new Variant(v);
        public static implicit operator Variant(Basis v) => new Variant(v);
        public static implicit operator Variant(Projection v) => new Variant(v);
        public static implicit operator Variant(Vector2I v) => new Variant(v);
        public static implicit operator Variant(Vector3I v) => new Variant(v);
        public static implicit operator Variant(Callable v) => new Variant(v);
        public static implicit operator Variant(int[] v) => new Variant(v);
        public static implicit operator Variant(string[] v) => new Variant(v);
        public static implicit operator Variant(long[] v) => new Variant(v);
        public static implicit operator Variant(float[] v) => new Variant(v);
        public static implicit operator Variant(double[] v) => new Variant(v);
        public static implicit operator Variant(Vector2[] v) => new Variant(v);
        public static implicit operator Variant(Vector3[] v) => new Variant(v);
        public static implicit operator Variant(Color[] v) => new Variant(v);
        public static implicit operator Variant(Vector4[] v) => new Variant(v);
        public Callable AsCallable() => value is Callable c ? c : default;
        public int AsInt32() => value is int i ? i : 0;
        public int[] AsInt32Array() => value as int[];
        public long AsInt64() => value is long l ? l : 0;
        public float AsSingle() => value is float f ? f : 0f;
        public bool AsBool() => value is bool b ? b : value is int i ? i != 0 : AsInt64() != 0;   // as Godot reads a number
        public string AsString() => value?.ToString() ?? "";
        public Vector2 AsVector2() => value is Vector2 v ? v : default;
        public Vector3 AsVector3() => value is Vector3 v ? v : default;
        public Vector3[] AsVector3Array() => value as Vector3[] ?? System.Array.Empty<Vector3>();
        public uint AsUInt32() => value is uint u ? u : 0;
        public GodotObject AsGodotObject() => value as GodotObject;
        public Collections.Dictionary AsGodotDictionary() => value as Collections.Dictionary;
        public T[] AsGodotObjectArray<T>() where T : GodotObject => value as T[] ?? System.Array.Empty<T>();
        public byte[] AsByteArray() => value as byte[] ?? System.Array.Empty<byte>();
        public long[] AsInt64Array() => value as long[] ?? System.Array.Empty<long>();
        public static implicit operator Variant(byte[] v) => new Variant(v);
        public static Variant From<T>(in T v) => new Variant(v);
        public static explicit operator double(Variant v) => v.AsDouble();
        public static explicit operator Vector2(Variant v) => v.AsVector2();
        public static explicit operator Vector2I(Variant v) => v.AsVector2I();
        public static explicit operator Vector3(Variant v) => v.AsVector3();
        public static explicit operator Vector3I(Variant v) => v.AsVector3I();
        public static explicit operator Color(Variant v) => v.AsColor();
        public static explicit operator GodotObject(Variant v) => v.AsGodotObject();
        public double AsDouble() => value is double d ? d : value is float f ? f : 0d;
        public Vector2I AsVector2I() => value is Vector2I v ? v : default;
        public Vector3I AsVector3I() => value is Vector3I v ? v : default;
        public Color AsColor() => value is Color v ? v : default;
        public StringName AsStringName() => AsString();
        public T As<T>() => value is T t ? t : default;
        public object Obj => value;
        // Godot's numbers of an int, the packed arrays, a Projection and a Dictionary, and Nil for all the others
        public enum Type : long
        {
            Nil, Int = 2, Projection = 19, Dictionary = 27, PackedByteArray = 29, PackedInt32Array, PackedInt64Array, PackedFloat32Array, PackedFloat64Array,
            PackedStringArray, PackedVector2Array, PackedVector3Array, PackedColorArray, PackedVector4Array, Max,
        }
        public Type VariantType => value switch
        {
            int or long => Type.Int,
            Projection => Type.Projection,
            Collections.Dictionary => Type.Dictionary,
            byte[] => Type.PackedByteArray,
            int[] => Type.PackedInt32Array,
            long[] => Type.PackedInt64Array,
            float[] => Type.PackedFloat32Array,
            double[] => Type.PackedFloat64Array,
            string[] => Type.PackedStringArray,
            Vector2[] => Type.PackedVector2Array,
            Vector3[] => Type.PackedVector3Array,
            Color[] => Type.PackedColorArray,
            Vector4[] => Type.PackedVector4Array,
            _ => Type.Nil,
        };
        // Godot's explicit casts out of a Variant: `(int)saved.GetValue(...)`
        public static explicit operator int(Variant v) => v.AsInt32();
        public static explicit operator long(Variant v) => v.AsInt64();
        public static explicit operator float(Variant v) => v.AsSingle();
        public static explicit operator bool(Variant v) => v.AsBool();
        public static explicit operator string(Variant v) => v.AsString();
    }

    public struct SignalAwaiter : INotifyCompletion
    {
        public SignalAwaiter GetAwaiter() => this;
        public bool IsCompleted => true;
        public Variant[] GetResult() => Array.Empty<Variant>();
        public void OnCompleted(Action continuation) { }
    }

    public enum Error { Ok, Failed }

    // Godot 4's Callable: a method of an object (`new Callable(node, MethodName.Hit)`) or a delegate (`Callable.From(...)`),
    // as a signal's `Connect` takes it
    public readonly struct Callable
    {
        readonly Delegate handed;
        readonly Action<Variant[]> called; // What `Call` runs, of a delegate whose values are read from Variants
        public Callable(GodotObject target, StringName method) { Target = target; Method = method; handed = null; called = null; }
        Callable(Delegate d, Action<Variant[]> called = null) { Target = null; Method = null; handed = d; this.called = called; }
        static T Taken<T>(Variant v) => typeof(T) == typeof(Variant) ? (T)(object)v : v.As<T>();
        public GodotObject Target { get; }
        public StringName Method { get; }
        public Delegate Delegate => handed;
        public Variant Call(params Variant[] args)
        {
            called?.Invoke(args);
            return default;
        }
        public void CallDeferred(params Variant[] args) { }
        public static Callable From(Action action) => new Callable(action);
        public static Callable From<T0>(Action<T0> action) => new Callable(action);
        public static Callable From<T0, T1>(Action<T0, T1> action) => new Callable(action, args => action(Taken<T0>(args[0]), Taken<T1>(args[1])));
        public static Callable From<T0, T1, T2>(Action<T0, T1, T2> action) => new Callable(action);
        public static Callable From<T0, T1, T2, T3>(Action<T0, T1, T2, T3> action) => new Callable(action);
        public static Callable From<TResult>(Func<TResult> func) => new Callable(func);
        public static Callable From<T0, TResult>(Func<T0, TResult> func) => new Callable(func);
        public static Callable From<T0, T1, TResult>(Func<T0, T1, TResult> func) => new Callable(func);
    }

    public class GodotObject : IDisposable
    {
        bool freed;
        public enum ConnectFlags : long { Deferred = 1, Persist = 2, OneShot = 4, ReferenceCounted = 8 }
        public virtual Variant Call(StringName method, params Variant[] args) => default;
        public Variant CallDeferred(StringName method, params Variant[] args) => default;
        public virtual Variant Get(StringName property) => default;
        public void Free() => freed = true;
        public static bool IsInstanceValid(GodotObject instance) => instance != null && !instance.freed;
        public class PropertyName { }
        public class MethodName { }
        public class SignalName { }
        public void Set(StringName property, Variant value) { }
        public void SetDeferred(StringName property, Variant value) { }
        public bool HasMethod(StringName method) => false;
        public void SetMeta(StringName name, Variant value) => (meta ??= new Dictionary<string, Variant>())[name] = value;
        public bool HasMeta(StringName name) => meta != null && meta.ContainsKey(name);
        Dictionary<string, Variant> meta;
        public bool HasSignal(StringName signal) => false;
        public Error Connect(StringName signal, Callable callable, uint flags = 0) => Error.Ok;
        public void Disconnect(StringName signal, Callable callable) { }
        public bool IsConnected(StringName signal, Callable callable) => false;
        public Error EmitSignal(StringName signal, params Variant[] args) => Error.Ok;
        public SignalAwaiter ToSignal(GodotObject source, StringName signal) => default;
        public void Dispose() { }
    }

    public class RefCounted : GodotObject { }

    // What a machine keeps of its own in user:// (a high score, settings): read and written in plain code, never the match's
    public class ConfigFile : RefCounted
    {
        public Error Load(string path) => Error.Failed;
        public Error Save(string path) => Error.Ok;
        public Variant GetValue(string section, string key, Variant @default = default) => @default;
        public void SetValue(string section, string key, Variant value) { }
        public bool HasSection(string section) => false;
        public bool HasSectionKey(string section, string key) => false;
        public void EraseSection(string section) { }
        public void Clear() { }
    }
    public class Resource : RefCounted
    {
        public string ResourcePath { get; set; }
    }

    public class Script : Resource { }
    public class Texture2D : Resource { }

    public class PackedScene : Resource
    {
        public Node Instantiate() => null;
        public T Instantiate<T>() where T : class => null;
    }

    public class MainLoop : GodotObject { }

    public class SceneTreeTimer : RefCounted
    {
        public new class SignalName
        {
            public static readonly StringName Timeout = "timeout";
        }
    }

    public class SceneTree : MainLoop
    {
        public new class SignalName
        {
            public static readonly StringName PhysicsFrame = "physics_frame";
            public static readonly StringName ProcessFrame = "process_frame";
        }
        public Window Root { get; } = new Window();
        public Node CurrentScene { get; set; }
        public Collections.Array<Node> GetNodesInGroup(StringName group)
        {
            var matches = new Collections.Array<Node>();
            Root.CollectGroup(group, matches);
            return matches;
        }
        public SceneTreeTimer CreateTimer(double timeSec, bool processAlways = true, bool processInPhysics = false, bool ignoreTimeScale = false) => new SceneTreeTimer();
        public Error ChangeSceneToFile(string path) => Error.Ok;
        public Error ChangeSceneToPacked(PackedScene packedScene) => Error.Ok;
        public Error ReloadCurrentScene() => Error.Ok;
    }

    public static class Engine
    {
        public static bool IsEditorHint() => false;
        public static int PhysicsTicksPerSecond { get; set; } = 60;
        public static MainLoop StandInMainLoop; // The stand-in's own: a test gives the tree its code finds
        public static MainLoop GetMainLoop() => StandInMainLoop;
    }

    public static class Time
    {
        public static ulong GetTicksMsec() => 0;
        public static ulong GetTicksUsec() => 0;
    }

    public static class OS
    {
        public static ulong GetThreadCallerId() => 1;
        public static ulong GetMainThreadId() => 1;
        public static Error ShellOpen(string uri) => Error.Ok;
    }

    public static class GD
    {
        public static void Print(params object[] what) { }
        public static void PrintS(params object[] what) { }
        public static void PrintT(params object[] what) { }
        public static void PrintRich(params object[] what) { }
        public static void PrintErr(params object[] what) { }
        // The errors pushed, which a test of the bridge reads (GodotBridgeTest): Godot's own GD keeps no such list
        public static readonly System.Collections.Generic.List<string> PushedErrors = new System.Collections.Generic.List<string>();
        public static void PushError(params object[] what) { PushedErrors.Add(string.Concat(what)); }
        public static void PushWarning(params object[] what) { }
        public static float Randf() => 0f;
        public static uint Randi() => 0;
        public static int Hash(Variant var) => 0;
        public static int RandRange(int from, int to) => 0;
        public static double RandRange(double from, double to) => 0.0;
        public static T Load<T>(string path) where T : class => null;
        public static Resource Load(string path) => null;
    }

    public static class ResourceLoader
    {
        public static T Load<T>(string path, string typeHint = null) where T : class => null;
        public static Resource Load(string path, string typeHint = null) => null;
    }

    public enum Key
    {
        None = 0, Space = 32,
        A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72, I = 73, J = 74, K = 75, L = 76, M = 77,
        N = 78, O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85, V = 86, W = 87, X = 88, Y = 89, Z = 90,
        Key0 = 48, Key1 = 49, Key2 = 50, Key3 = 51, Key4 = 52, Key5 = 53, Key6 = 54, Key7 = 55, Key8 = 56, Key9 = 57,
        Escape = 4194305, Tab = 4194306, Backspace = 4194308, Enter = 4194309,
        Left = 4194319, Up = 4194320, Right = 4194321, Down = 4194322,
        Shift = 4194325, Ctrl = 4194326, Alt = 4194328,
    }

    public enum MouseButton
    {
        None = 0, Left = 1, Right = 2, Middle = 3, WheelUp = 4, WheelDown = 5,
    }

    public static class Input
    {
        public static Vector2 GetVector(StringName negativeX, StringName positiveX, StringName negativeY, StringName positiveY, float deadzone = -1f) => default;
        public static float GetAxis(StringName negativeAction, StringName positiveAction) => 0f;
        public static float GetActionStrength(StringName action, bool exactMatch = false) => 0f;
        public static bool IsActionPressed(StringName action, bool exactMatch = false) => false;
        public static bool IsActionJustPressed(StringName action, bool exactMatch = false) => false;
        public static bool IsActionJustReleased(StringName action, bool exactMatch = false) => false;
        public static float GetActionRawStrength(StringName action, bool exactMatch = false) => 0f;
        public static bool IsKeyPressed(Key keycode) => false;
        public static bool IsPhysicalKeyPressed(Key keycode) => false;
        public static bool IsMouseButtonPressed(MouseButton button) => false;
    }

    public class InputEvent : Resource
    {
        public bool IsActionPressed(StringName action, bool allowEcho = false, bool exactMatch = false) => false;
        public bool IsActionReleased(StringName action, bool exactMatch = false) => false;
    }
    public class InputEventMouseMotion : InputEvent { public Vector2 Relative { get; set; } }

    public class Node : GodotObject
    {
        readonly List<Node> _children = new List<Node>();
        Node _parent;
        readonly HashSet<string> _groups = new HashSet<string>();
        public void AddToGroup(StringName group, bool persistent = false) => _groups.Add(group);
        public void RemoveFromGroup(StringName group) => _groups.Remove(group);
        internal void CollectGroup(StringName group, Collections.Array<Node> matches)
        {
            if (_groups.Contains(group)) matches.Add(this);
            foreach (var child in _children) child.CollectGroup(group, matches);
        }
        public StringName Name { get; set; }
        public string SceneFilePath { get; set; }
        public enum ProcessModeEnum : long { Inherit = 0, Pausable = 1, WhenPaused = 2, Always = 3, Disabled = 4 }
        public new class PropertyName : GodotObject.PropertyName { public static readonly StringName ProcessMode = "process_mode"; }
        public ProcessModeEnum ProcessMode { get; set; }
        public bool CanProcess() => true;
        public Node Owner { get; set; }
        public Node GetOwner() => Owner;
        public T GetOwner<T>() where T : class => Owner as T;
        public T GetOwnerOrNull<T>() where T : class => Owner as T;
        public new class MethodName
        {
            public static readonly StringName AddChild = "add_child";
            public static readonly StringName AddSibling = "add_sibling";
        }

        public virtual void _Ready() { }
        public virtual void _Process(double delta) { }
        public virtual void _PhysicsProcess(double delta) { }
        public virtual void _EnterTree() { }
        public virtual void _ExitTree() { }
        public virtual void _Input(InputEvent @event) { }
        public virtual void _UnhandledInput(InputEvent @event) { }

        public Node GetParent() => _parent;
        public T GetParent<T>() where T : class => _parent as T;
        public int GetChildCount(bool includeInternal = false) => _children.Count;
        public Node GetChild(int idx, bool includeInternal = false) => _children[idx];
        public T GetChild<T>(int idx, bool includeInternal = false) where T : class => null;
        public void Reparent(Node newParent, bool keepGlobalTransform = true) { }
        public Node GetNode(NodePath path) => null;
        public T GetNode<T>(NodePath path) where T : class => null;
        public Node GetNodeOrNull(NodePath path) => _children.Find(child => (string)child.Name == path?.ToString());
        public T GetNodeOrNull<T>(NodePath path) where T : class => null;
        public bool IsInsideTree() => false;
        public SceneTree GetTree() => null;
        public Viewport GetViewport() => null;
        public double GetProcessDeltaTime() => 0.0;
        public double GetPhysicsProcessDeltaTime() => 0.0;
        public void AddChild(Node node, bool forceReadableName = false) { if (node == null) return; _children.Add(node); node._parent = this; }
        public void AddSibling(Node sibling, bool forceReadableName = false) { }
        public void QueueFree() { }
        public void SetMultiplayerAuthority(int id, bool recursive = true) { }
        public int GetMultiplayerAuthority() => 1;
        public MultiplayerApi Multiplayer => null;
        public Error Rpc(StringName method, params Variant[] args) => Error.Ok;
        public Error RpcId(long peerId, StringName method, params Variant[] args) => Error.Ok;
        public bool IsMultiplayerAuthority() => true;
    }

    public class CanvasItem : Node
    {
        public Color Modulate { get; set; }
        public int ZIndex { get; set; }
        public bool Visible { get; set; } = true;
        public void Show() => Visible = true;
        public void Hide() => Visible = false;
        public Vector2 GetGlobalMousePosition() => Vector2.Zero;
        public Rect2 GetViewportRect() => default;
        public World2D GetWorld2D() => new World2D();
    }

    public class Window : Viewport { }

    public class Viewport : Node
    {
        public Camera3D GetCamera3D() => null;
        public Camera2D GetCamera2D() => null;
        public Vector2 GetMousePosition() => Vector2.Zero;
        public Rect2 GetVisibleRect() => default;
    }

    public class Camera3D : Node3D
    {
        public float Fov { get; set; } = 75f;
        public float Near { get; set; } = 0.05f;
        public float Far { get; set; } = 4000f;
        public float Size { get; set; } = 1f;
        public float HOffset { get; set; }
        public float VOffset { get; set; }
        public Vector3 ProjectRayOrigin(Vector2 screenPoint) => Vector3.Zero;
        public Vector3 ProjectRayNormal(Vector2 screenPoint) => Vector3.Zero;
        public Vector3 ProjectLocalRayNormal(Vector2 screenPoint) => Vector3.Zero;
        public Vector3 ProjectPosition(Vector2 screenPoint, float zDepth) => Vector3.Zero;
        public Vector2 UnprojectPosition(Vector3 worldPoint) => Vector2.Zero;
        public bool IsPositionBehind(Vector3 worldPoint) => false;
    }

    public class XROrigin3D : Node3D { }

    public class XRCamera3D : Camera3D { }

    public class XRController3D : Node3D
    {
        public float GetFloat(StringName name) => 0f;
        public Vector2 GetVector2(StringName name) => Vector2.Zero;
        public bool IsButtonPressed(StringName name) => false;
    }

    public class Camera2D : Node2D
    {
        public Vector2 Zoom { get; set; } = Vector2.One;
        public Vector2 Offset { get; set; }
        public Vector2 GetScreenCenterPosition() => Vector2.Zero;
        public Vector2 GetTargetPosition() => Vector2.Zero;
    }

    public class CanvasLayer : Node
    {
        public bool Visible { get; set; } = true;
        public void Show() => Visible = true;
        public void Hide() => Visible = false;
    }

    public class Control : CanvasItem
    {
        public enum FocusModeEnum : long { None = 0, Click = 1, All = 2 }
        public FocusModeEnum FocusMode { get; set; } = FocusModeEnum.None;
        public Vector2 CustomMinimumSize { get; set; }
        public void GrabFocus() { }
        public void ReleaseFocus() { }
    }
    public class Container : Control { }
    public class BoxContainer : Container { }
    public class VBoxContainer : BoxContainer { }
    public class HBoxContainer : BoxContainer { }
    public class TextServer { public enum AutowrapMode : long { Off = 0, Arbitrary = 1, Word = 2, WordSmart = 3 } }
    public class Label : Control
    {
        public string Text { get; set; }
        public TextServer.AutowrapMode AutowrapMode { get; set; } = TextServer.AutowrapMode.Off;
    }
    public class LineEdit : Control
    {
        public string Text { get; set; } = "";
        public string PlaceholderText { get; set; } = "";
        public bool Editable { get; set; } = true;
        public void Clear() => Text = "";
    }
    public class Range : Control
    {
        public double MinValue { get; set; }
        public double MaxValue { get; set; } = 100;
        public double Value { get; set; }
    }
    public class ProgressBar : Range { }
    public class BaseButton : Control
    {
        public event Action Pressed;
        protected void OnPressed() => Pressed?.Invoke();
        public bool Disabled { get; set; }
    }
    public class Button : BaseButton { public string Text { get; set; } = ""; }

    // Godot's string methods, as extensions of C#'s string
    public static class StringExtensions
    {
        public static string StripEdges(this string instance, bool left = true, bool right = true) =>
            left && right ? instance.Trim() : left ? instance.TrimStart() : right ? instance.TrimEnd() : instance;
    }

    public class AnimationPlayer : Node
    {
        public void Play(StringName name = null, double customBlend = -1, float customSpeed = 1f, bool fromEnd = false) { }
        public void Stop(bool keepState = false) { }
    }

    public class Node3D : Node
    {
        public Vector3 Position { get; set; }
        public Vector3 GlobalPosition { get; set; }
        public Vector3 Rotation { get; set; }
        public Vector3 GlobalRotation { get; set; }
        public Vector3 RotationDegrees { get; set; }
        public Vector3 GlobalRotationDegrees { get; set; }
        public Quaternion Quaternion { get; set; } = Quaternion.Identity;
        public Basis Basis { get; set; } = Basis.Identity;
        public Basis GlobalBasis { get; set; } = Basis.Identity;
        public Vector3 Scale { get; set; } = Vector3.One;
        public Transform3D Transform { get; set; } = Transform3D.Identity;
        public Transform3D GlobalTransform { get; set; } = Transform3D.Identity;
        public bool Visible { get; set; } = true;
        public void Show() => Visible = true;
        public void Hide() => Visible = false;
        public void LookAt(Vector3 target, Vector3? up = null, bool useModelFront = false) { }
        public void Rotate(Vector3 axis, float angle) { }
        public void GlobalRotate(Vector3 axis, float angle) { }
        public void RotateObjectLocal(Vector3 axis, float angle) { }
        public void Translate(Vector3 offset) { }
        public void GlobalTranslate(Vector3 offset) { }
        public void RotateX(float angle) { }
        public void RotateY(float angle) { }
        public void RotateZ(float angle) { }
        public void TranslateObjectLocal(Vector3 offset) { }
        public Vector3 ToLocal(Vector3 globalPoint) => default;
        public World3D GetWorld3D() => new World3D();
    }

    public class AudioStreamPlayer2D : Node2D
    {
        public void Play(float fromPosition = 0f) { }
        public void Stop() { }
    }

    public class AudioStreamPlayer3D : Node3D
    {
        public void Play(float fromPosition = 0f) { }
        public void Stop() { }
    }

    public class Material : Resource { }
    public class BaseMaterial3D : Material
    {
        public Color AlbedoColor { get; set; }
    }
    public class StandardMaterial3D : BaseMaterial3D { }

    public class MeshInstance3D : Node3D
    {
        public Material GetSurfaceOverrideMaterial(int surface) => null;
        public void SetSurfaceOverrideMaterial(int surface, Material material) { }
    }

    public class Marker3D : Node3D { }
    public class Marker2D : Node2D { }

    public class NavigationMesh : Resource { }
    public class NavigationRegion3D : Node3D
    {
        public bool Enabled { get; set; }
        public uint NavigationLayers { get; set; }
        public NavigationMesh NavigationMesh { get; set; }
        public float TravelCost { get; set; }
        public float EnterCost { get; set; }
        public bool UseEdgeConnections { get; set; }
        public bool GetNavigationLayerValue(int layerNumber) => default;
        public void SetNavigationLayerValue(int layerNumber, bool value) { }
        public void BakeNavigationMesh(bool onThread = true) { }
        public void SetNavigationMap(Rid navigationMap) { }
        public Rid GetNavigationMap() => default;
        public Rid GetRid() => default;
    }
    public class NavigationObstacle3D : Node3D
    {
        public float Radius { get; set; }
        public float Height { get; set; }
        public Vector3[] Vertices { get; set; }
        public Vector3 Velocity { get; set; }
        public bool AvoidanceEnabled { get; set; }
        public uint AvoidanceLayers { get; set; }
        public bool Use3DAvoidance { get; set; }
        public bool AffectNavigationMesh { get; set; }
        public bool CarveNavigationMesh { get; set; }
        public bool GetAvoidanceLayerValue(int layerNumber) => default;
        public void SetAvoidanceLayerValue(int layerNumber, bool value) { }
        public void SetNavigationMap(Rid navigationMap) { }
        public Rid GetNavigationMap() => default;
        public Rid GetRid() => default;
    }
    public class NavigationLink3D : Node3D
    {
        public bool Enabled { get; set; }
        public bool Bidirectional { get; set; }
        public uint NavigationLayers { get; set; }
        public Vector3 StartPosition { get; set; }
        public Vector3 EndPosition { get; set; }
        public float EnterCost { get; set; }
        public float TravelCost { get; set; }
        public bool GetNavigationLayerValue(int layerNumber) => default;
        public void SetNavigationLayerValue(int layerNumber, bool value) { }
        public Vector3 GetGlobalStartPosition() => default;
        public void SetGlobalStartPosition(Vector3 position) { }
        public Vector3 GetGlobalEndPosition() => default;
        public void SetGlobalEndPosition(Vector3 position) { }
        public void SetNavigationMap(Rid navigationMap) { }
        public Rid GetNavigationMap() => default;
        public Rid GetRid() => default;
    }
    public class NavigationPathQueryResult3D : RefCounted
    {
        public enum PathSegmentType : long { Region = 0, Link = 1 }
    }
    public class NavigationObstacle2D : Node2D { }
    public class NavigationLink2D : Node2D { }
    public class NavigationAgent3D : Node
    {
        public Vector3 TargetPosition { get; set; }
        public Vector3 GetNextPathPosition() => default;
    }

    public class RayCast3D : Node3D
    {
        public bool Enabled { get; set; }
        public Vector3 TargetPosition { get; set; }
        public uint CollisionMask { get; set; }
        public bool ExcludeParent { get; set; }
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; }
        public bool HitFromInside { get; set; }
        public bool HitBackFaces { get; set; }
        public void ForceRaycastUpdate() { }
        public bool IsColliding() => default;
        public Vector3 GetCollisionPoint() => default;
        public Vector3 GetCollisionNormal() => default;
        public GodotObject GetCollider() => default;
        public int GetColliderShape() => default;
        public void AddException(CollisionObject3D node) { }
        public void SetCollisionMaskValue(int layerNumber, bool value) { }
    }

    public class RayCast2D : Node2D
    {
        public bool Enabled { get; set; }
        public Vector2 TargetPosition { get; set; }
        public uint CollisionMask { get; set; }
        public bool ExcludeParent { get; set; }
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; }
        public bool HitFromInside { get; set; }
        public void ForceRaycastUpdate() { }
        public bool IsColliding() => default;
        public Vector2 GetCollisionPoint() => default;
        public Vector2 GetCollisionNormal() => default;
        public GodotObject GetCollider() => default;
        public int GetColliderShape() => default;
        public void AddException(CollisionObject2D node) { }
        public void SetCollisionMaskValue(int layerNumber, bool value) { }
    }

    public class Label3D : Node3D
    {
        public string Text { get; set; }
    }

    public class Node2D : CanvasItem
    {
        public Vector2 Position { get; set; }
        public Vector2 GlobalPosition { get; set; }
        public float Rotation { get; set; }
        public float GlobalRotation { get; set; }
        public float RotationDegrees { get; set; }
        public float GlobalRotationDegrees { get; set; }
        public Vector2 Scale { get; set; } = Vector2.One;
        public Transform2D Transform { get; set; } = Transform2D.Identity;
        public Transform2D GlobalTransform { get; set; } = Transform2D.Identity;
        public void LookAt(Vector2 point) { }
        public void Rotate(float radians) { }
        public void Translate(Vector2 offset) { }
        public Vector2 ToLocal(Vector2 globalPoint) => default;
        public Vector2 ToGlobal(Vector2 localPoint) => default;
        public void GlobalTranslate(Vector2 offset) { }
        public void MoveLocalX(float delta, bool scaled = false) { }
        public void MoveLocalY(float delta, bool scaled = false) { }
    }

    // ---- Physics 3D ----

    public class CollisionObject3D : Node3D
    {
        public uint CollisionLayer { get; set; } = 1;
        public uint CollisionMask { get; set; } = 1;
        public void SetCollisionLayerValue(int layerNumber, bool value) { }
        public void SetCollisionMaskValue(int layerNumber, bool value) { }
        public bool GetCollisionLayerValue(int layerNumber) => false;
        public bool GetCollisionMaskValue(int layerNumber) => false;
        public Rid GetRid() => default;
    }

    public class KinematicCollision3D : RefCounted
    {
        public Vector3 GetTravel() => default;
        public Vector3 GetRemainder() => default;
        public float GetDepth() => 0f;
        public int GetCollisionCount() => 0;
        public Vector3 GetPosition(int collisionIndex = 0) => default;
        public Vector3 GetNormal(int collisionIndex = 0) => default;
        public float GetAngle(int collisionIndex = 0, Vector3? upDirection = null) => 0f;
        public GodotObject GetCollider(int collisionIndex = 0) => null;
        public Vector3 GetColliderVelocity(int collisionIndex = 0) => default;
    }

    public class KinematicCollision2D : RefCounted
    {
        public Vector2 GetTravel() => default;
        public Vector2 GetRemainder() => default;
        public float GetDepth() => 0f;
        public Vector2 GetPosition() => default;
        public Vector2 GetNormal() => default;
        public float GetAngle(Vector2? upDirection = null) => 0f;
        public GodotObject GetCollider() => null;
        public Vector2 GetColliderVelocity() => default;
    }

    public class PhysicsBody3D : CollisionObject3D
    {
        public Vector3 GetGravity() => Vector3.Zero;
        public KinematicCollision3D MoveAndCollide(Vector3 motion, bool testOnly = false, float safeMargin = 0.001f, bool recoveryAsCollision = false, int maxCollisions = 1) => null;
        public bool TestMove(Transform3D from, Vector3 motion, KinematicCollision3D collision = null, float safeMargin = 0.001f, bool recoveryAsCollision = false, int maxCollisions = 1) => false;
        public bool AxisLockLinearX { get; set; }
        public bool AxisLockLinearY { get; set; }
        public bool AxisLockLinearZ { get; set; }
        public bool AxisLockAngularX { get; set; }
        public bool AxisLockAngularY { get; set; }
        public bool AxisLockAngularZ { get; set; }
    }
    public class StaticBody3D : PhysicsBody3D
    {
        public new class PropertyName : PhysicsBody3D.PropertyName { public static readonly StringName ConstantLinearVelocity = "constant_linear_velocity", ConstantAngularVelocity = "constant_angular_velocity"; }
        public Vector3 ConstantLinearVelocity { get; set; }
        public Vector3 ConstantAngularVelocity { get; set; }
    }

    public class RigidBody3D : PhysicsBody3D
    {
        public enum FreezeModeEnum { Static = 0, Kinematic = 1 }
        public Vector3 LinearVelocity { get; set; }
        public Vector3 AngularVelocity { get; set; }
        public float Mass { get; set; } = 1f;
        public float GravityScale { get; set; } = 1f;
        public float LinearDamp { get; set; }
        public float AngularDamp { get; set; }
        public bool Freeze { get; set; }
        public FreezeModeEnum FreezeMode { get; set; }
        public void ApplyCentralImpulse(Vector3 impulse) { }
        public void ApplyImpulse(Vector3 impulse, Vector3? position = null) { }
        public void ApplyCentralForce(Vector3 force) { }
        public void ApplyForce(Vector3 force, Vector3? position = null) { }
        public void ApplyTorque(Vector3 torque) { }
        public void ApplyTorqueImpulse(Vector3 impulse) { }
        public virtual void _IntegrateForces(PhysicsDirectBodyState3D state) { }
    }

    public class PhysicsDirectBodyState3D : GodotObject
    {
        public void ApplyCentralForce(Vector3? force = null) { }
    }

    public class VehicleBody3D : RigidBody3D
    {
        public float EngineForce { get; set; }
        public float Brake { get; set; }
        public float Steering { get; set; }
    }

    public class CollisionShape3D : Node3D
    {
        public new class PropertyName { public static readonly StringName Disabled = "disabled"; }
        public bool Disabled { get; set; }
        public Shape3D Shape { get; set; }
    }

    public class VehicleWheel3D : Node3D
    {
        public float EngineForce { get; set; }
        public float Brake { get; set; }
        public float Steering { get; set; }
        public bool UseAsTraction { get; set; }
        public bool UseAsSteering { get; set; }
        public float WheelRollInfluence { get; set; } = 0.1f;
        public float WheelRadius { get; set; } = 0.5f;
        public float WheelRestLength { get; set; } = 0.15f;
        public float WheelFrictionSlip { get; set; } = 10.5f;
        public float SuspensionTravel { get; set; } = 0.2f;
        public float SuspensionStiffness { get; set; } = 5.88f;
        public float SuspensionMaxForce { get; set; } = 6000f;
        public float DampingCompression { get; set; } = 0.83f;
        public float DampingRelaxation { get; set; } = 0.88f;
        public bool IsInContact() => false;
        public Node3D GetContactBody() => null;
        public Vector3 GetContactPoint() => default;
        public Vector3 GetContactNormal() => default;
        public float GetRpm() => 0f;
        public float GetSkidinfo() => 0f;
    }

    public class AnimatableBody3D : StaticBody3D { }
    public class Area3D : CollisionObject3D
    {
        public new class PropertyName : CollisionObject3D.PropertyName { public static readonly StringName Monitoring = "monitoring"; }
        public bool Monitoring { get; set; } = true;
        public bool Monitorable { get; set; } = true;
    }

    public class Shape3D : Resource { public float Margin { get; set; } = 0.04f; }
    public class ConvexPolygonShape3D : Shape3D { }
    public class BoxShape3D : Shape3D { public Vector3 Size { get; set; } = Vector3.One; }
    public class SphereShape3D : Shape3D { public float Radius { get; set; } = 0.5f; }
    public class CapsuleShape3D : Shape3D { public float Radius { get; set; } = 0.5f; public float Height { get; set; } = 2f; }
    public class CylinderShape3D : Shape3D { public float Height { get; set; } = 2f; public float Radius { get; set; } = 0.5f; }

    public class PhysicsRayQueryParameters3D : RefCounted
    {
        public Vector3 From { get; set; }
        public Vector3 To { get; set; }
        public uint CollisionMask { get; set; } = uint.MaxValue;
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; } = true;
        public bool HitFromInside { get; set; }
        public bool HitBackFaces { get; set; } = true;
        public Collections.Array<Rid> Exclude { get; set; }
        public static PhysicsRayQueryParameters3D Create(Vector3 from, Vector3 to, uint collisionMask = uint.MaxValue, Collections.Array<Rid> exclude = null)
            => new PhysicsRayQueryParameters3D { From = from, To = to, CollisionMask = collisionMask, Exclude = exclude };
    }

    public class PhysicsShapeQueryParameters3D : RefCounted
    {
        public Shape3D Shape { get; set; }
        public Transform3D Transform { get; set; } = Transform3D.Identity;
        public Vector3 Motion { get; set; }
        public float Margin { get; set; }
        public uint CollisionMask { get; set; } = uint.MaxValue;
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; } = true;
        public Collections.Array<Rid> Exclude { get; set; }
    }

    public struct Rid { }

    public class PhysicsDirectSpaceState3D : GodotObject
    {
        public Collections.Dictionary IntersectRay(PhysicsRayQueryParameters3D parameters) => new Collections.Dictionary();
        public Collections.Array<Collections.Dictionary> IntersectShape(PhysicsShapeQueryParameters3D parameters, int maxResults = 32) => new Collections.Array<Collections.Dictionary>();
        public float[] CastMotion(PhysicsShapeQueryParameters3D parameters) => new[] { 1f, 1f };
    }

    public class World3D : Resource
    {
        public PhysicsDirectSpaceState3D DirectSpaceState => new PhysicsDirectSpaceState3D();
    }

    // ---- Physics 2D ----

    public class TileMapPattern : Resource { }

    // (which Godot keeps for older projects: Lowerer.Unity.Tilemaps.cs)
    public class TileMap : Node2D
    {
        public void SetCell(int layer, Vector2I coords, int sourceId = -1, Vector2I? atlasCoords = null, int alternativeTile = 0) { }
        public void EraseCell(int layer, Vector2I coords) { }
    }

    public class TileMapLayer : Node2D
    {
        public bool Enabled { get; set; } = true;
        public bool CollisionEnabled { get; set; } = true;
        public bool NavigationEnabled { get; set; } = true;
        public bool OcclusionEnabled { get; set; } = true;
        public bool UseKinematicBodies { get; set; }
        public int YSortOrigin { get; set; }
        public TileSet TileSet { get; set; }
        public void SetCell(Vector2I coords, int sourceId = -1, Vector2I? atlasCoords = null, int alternativeTile = 0) { }
        public void EraseCell(Vector2I coords) { }
        public void Clear() { }
        public int GetCellSourceId(Vector2I coords, bool useProxies = false) => -1;
        public Vector2I GetCellAtlasCoords(Vector2I coords, bool useProxies = false) => default;
        public int GetCellAlternativeTile(Vector2I coords, bool useProxies = false) => -1;
        public TileData GetCellTileData(Vector2I coords) => null;
        public bool IsCellFlippedH(Vector2I coords) => false;
        public bool IsCellFlippedV(Vector2I coords) => false;
        public bool IsCellTransposed(Vector2I coords) => false;
        public Collections.Array<Vector2I> GetUsedCells() => new Collections.Array<Vector2I>();
        public Collections.Array<Vector2I> GetUsedCellsById(int sourceId = -1, Vector2I? atlasCoords = null, int alternativeTile = -1) => new Collections.Array<Vector2I>();
        public Rect2I GetUsedRect() => default;
        public Vector2 MapToLocal(Vector2I mapPosition) => default;
        public Vector2I LocalToMap(Vector2 localPosition) => default;
        public Vector2I GetNeighborCell(Vector2I coords, TileSet.CellNeighbor neighbor) => default;
        public Collections.Array<Vector2I> GetSurroundingCells(Vector2I coords) => new Collections.Array<Vector2I>();
        public TileMapPattern GetPattern(Collections.Array<Vector2I> coordsArray) => null;
        public void SetPattern(Vector2I position, TileMapPattern pattern) { }
        public void SetCellsTerrainConnect(Collections.Array<Vector2I> cells, int terrainSet, int terrain, bool ignoreEmptyTerrains = true) { }
        public void SetCellsTerrainPath(Collections.Array<Vector2I> path, int terrainSet, int terrain, bool ignoreEmptyTerrains = true) { }
        public bool HasBodyRid(Rid body) => false;
        public Vector2I GetCoordsForBodyRid(Rid body) => default;
        public void UpdateInternals() { }
        public void NotifyRuntimeTileDataUpdate() { }
        public void FixInvalidTiles() { }
    }

    public class TileData : GodotObject
    {
        public int Terrain { get; set; }
        public int TerrainSet { get; set; }
        public float Probability { get; set; } = 1f;
        public Color Modulate { get; set; }
        public int ZIndex { get; set; }
        public bool FlipH { get; set; }
        public Variant GetCustomData(string layerName) => default;
        public bool HasCustomData(string layerName) => false;
        public Variant GetCustomDataByLayerId(int layerId) => default;
        public void SetCustomData(string layerName, Variant value) { }
        public int GetCollisionPolygonsCount(int layerId) => 0;
        public Vector2[] GetCollisionPolygonPoints(int layerId, int polygonIndex) => System.Array.Empty<Vector2>();
    }

    public class TileSet : Resource
    {
        public enum CellNeighbor : long
        {
            RightSide, RightCorner, BottomRightSide, BottomRightCorner, BottomSide, BottomCorner, BottomLeftSide, BottomLeftCorner,
            LeftSide, LeftCorner, TopLeftSide, TopLeftCorner, TopSide, TopCorner, TopRightSide, TopRightCorner,
        }
        public Vector2I TileSize { get; set; }
        public int GetSourceCount() => 0;
    }

    public class TileSetAtlasSource : Resource
    {
        public const long TransformFlipH = 4096;
        public const long TransformFlipV = 8192;
        public const long TransformTranspose = 16384;
    }

    public class CollisionShape2D : Node2D
    {
        public new class PropertyName { public static readonly StringName Disabled = "disabled"; }
        public bool Disabled { get; set; }
        public Shape2D Shape { get; set; }
        public bool OneWayCollision { get; set; }
    }

    public class CollisionPolygon2D : Node2D
    {
        public new class PropertyName { public static readonly StringName Disabled = "disabled"; }
        public bool Disabled { get; set; }
        public Vector2[] Polygon { get; set; }
    }

    public class CollisionObject2D : Node2D
    {
        public uint CollisionLayer { get; set; } = 1;
        public uint CollisionMask { get; set; } = 1;
        public void SetCollisionLayerValue(int layerNumber, bool value) { }
        public void SetCollisionMaskValue(int layerNumber, bool value) { }
        public bool GetCollisionLayerValue(int layerNumber) => false;
        public bool GetCollisionMaskValue(int layerNumber) => false;
        public Rid GetRid() => default;
    }

    public class PhysicsBody2D : CollisionObject2D
    {
        public Vector2 GetGravity() => Vector2.Zero;
        public KinematicCollision2D MoveAndCollide(Vector2 motion, bool testOnly = false, float safeMargin = 0.08f, bool recoveryAsCollision = false) => null;
        public bool TestMove(Transform2D from, Vector2 motion, KinematicCollision2D collision = null, float safeMargin = 0.08f, bool recoveryAsCollision = false) => false;
    }
    public class StaticBody2D : PhysicsBody2D
    {
        public new class PropertyName : PhysicsBody2D.PropertyName { public static readonly StringName ConstantLinearVelocity = "constant_linear_velocity", ConstantAngularVelocity = "constant_angular_velocity"; }
        public Vector2 ConstantLinearVelocity { get; set; }
        public float ConstantAngularVelocity { get; set; }
    }

    public class RigidBody2D : PhysicsBody2D
    {
        public enum FreezeModeEnum { Static = 0, Kinematic = 1 }
        public Vector2 LinearVelocity { get; set; }
        public float AngularVelocity { get; set; }
        public float Mass { get; set; } = 1f;
        public float GravityScale { get; set; } = 1f;
        public float LinearDamp { get; set; }
        public float AngularDamp { get; set; }
        public bool Freeze { get; set; }
        public FreezeModeEnum FreezeMode { get; set; }
        public void ApplyCentralImpulse(Vector2 impulse) { }
        public void ApplyImpulse(Vector2 impulse, Vector2? position = null) { }
        public void ApplyCentralForce(Vector2 force) { }
        public void ApplyForce(Vector2 force, Vector2? position = null) { }
        public void ApplyTorque(float torque) { }
        public void ApplyTorqueImpulse(float impulse) { }
        public virtual void _IntegrateForces(PhysicsDirectBodyState2D state) { }
    }

    public class PhysicsDirectBodyState2D : GodotObject
    {
        public void ApplyCentralForce(Vector2? force = null) { }
    }

    public class AnimatableBody2D : StaticBody2D { }
    public class Area2D : CollisionObject2D
    {
        public new class PropertyName : CollisionObject2D.PropertyName { public static readonly StringName Monitoring = "monitoring"; }
        public bool Monitoring { get; set; } = true;
        public bool Monitorable { get; set; } = true;
    }

    public class CharacterBody3D : PhysicsBody3D
    {
        public Vector3 Velocity { get; set; }
        public Vector3 UpDirection { get; set; } = Vector3.Up;
        public float FloorMaxAngle { get; set; } = 0.785398f;
        public float FloorSnapLength { get; set; } = 0.1f;
        public float SafeMargin { get; set; } = 0.001f;
        public int MaxSlides { get; set; } = 4;
        public bool FloorStopOnSlope { get; set; } = true;
        public bool MoveAndSlide() => false;
        public bool IsOnFloor() => false;
        public bool IsOnWall() => false;
        public bool IsOnCeiling() => false;
        public bool IsOnFloorOnly() => false;
        public bool IsOnWallOnly() => false;
        public bool IsOnCeilingOnly() => false;
        public Vector3 GetFloorNormal() => Vector3.Zero;
        public Vector3 GetWallNormal() => Vector3.Zero;
        public Vector3 GetPlatformVelocity() => Vector3.Zero;
        public int GetSlideCollisionCount() => 0;
        public KinematicCollision3D GetSlideCollision(int slideIdx) => null;
        public KinematicCollision3D GetLastSlideCollision() => null;
        public Vector3 GetRealVelocity() => Vector3.Zero;
        public Vector3 GetLastMotion() => Vector3.Zero;
    }

    public class CharacterBody2D : PhysicsBody2D
    {
        public Vector2 Velocity { get; set; }
        public bool MoveAndSlide() => false;
        public bool IsOnFloor() => false;
        public bool IsOnWall() => false;
        public bool IsOnCeiling() => false;
        public bool IsOnFloorOnly() => false;
        public bool IsOnWallOnly() => false;
        public bool IsOnCeilingOnly() => false;
        public Vector2 GetFloorNormal() => Vector2.Zero;
        public Vector2 GetWallNormal() => Vector2.Zero;
        public Vector2 GetPlatformVelocity() => Vector2.Zero;
        public int GetSlideCollisionCount() => 0;
        public KinematicCollision2D GetSlideCollision(int slideIdx) => null;
        public KinematicCollision2D GetLastSlideCollision() => null;
        public Vector2 GetRealVelocity() => Vector2.Zero;
        public Vector2 GetLastMotion() => Vector2.Zero;
    }

    public class Shape2D : Resource { }
    public class RectangleShape2D : Shape2D { public Vector2 Size { get; set; } = new Vector2(20, 20); }
    public class CircleShape2D : Shape2D { public float Radius { get; set; } = 10f; }
    public class SegmentShape2D : Shape2D { public Vector2 A { get; set; } public Vector2 B { get; set; } = new Vector2(0f, 10f); }
    public class CapsuleShape2D : Shape2D { public float Radius { get; set; } = 10f; public float Height { get; set; } = 30f; }

    public class PhysicsRayQueryParameters2D : RefCounted
    {
        public Vector2 From { get; set; }
        public Vector2 To { get; set; }
        public uint CollisionMask { get; set; } = uint.MaxValue;
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; } = true;
        public bool HitFromInside { get; set; }
        public Collections.Array<Rid> Exclude { get; set; }
        public static PhysicsRayQueryParameters2D Create(Vector2 from, Vector2 to, uint collisionMask = uint.MaxValue, Collections.Array<Rid> exclude = null)
            => new PhysicsRayQueryParameters2D { From = from, To = to, CollisionMask = collisionMask, Exclude = exclude };
    }

    public class PhysicsShapeQueryParameters2D : RefCounted
    {
        public Shape2D Shape { get; set; }
        public Transform2D Transform { get; set; } = Transform2D.Identity;
        public Vector2 Motion { get; set; }
        public float Margin { get; set; }
        public uint CollisionMask { get; set; } = uint.MaxValue;
        public bool CollideWithAreas { get; set; }
        public bool CollideWithBodies { get; set; } = true;
        public Collections.Array<Rid> Exclude { get; set; }
    }

    public class PhysicsDirectSpaceState2D : GodotObject
    {
        public Collections.Dictionary IntersectRay(PhysicsRayQueryParameters2D parameters) => new Collections.Dictionary();
        public Collections.Array<Collections.Dictionary> IntersectShape(PhysicsShapeQueryParameters2D parameters, int maxResults = 32) => new Collections.Array<Collections.Dictionary>();
        public float[] CastMotion(PhysicsShapeQueryParameters2D parameters) => new[] { 1f, 1f };
    }

    public class Joint3D : Node3D
    {
        public NodePath NodeA { get; set; }
        public NodePath NodeB { get; set; }
        public bool ExcludeNodesFromCollision { get; set; } = true;
    }

    public class PinJoint3D : Joint3D { }
    public class HingeJoint3D : Joint3D { }
    public class SliderJoint3D : Joint3D { }
    public class ConeTwistJoint3D : Joint3D { }
    public class Generic6DofJoint3D : Joint3D { }

    public class World2D : Resource
    {
        public PhysicsDirectSpaceState2D DirectSpaceState => new PhysicsDirectSpaceState2D();
    }

    namespace Collections
    {
        public class Dictionary : IEnumerable<KeyValuePair<Variant, Variant>>, IDisposable
        {
            public void Dispose() { }
            readonly Dictionary<string, Variant> data = new Dictionary<string, Variant>();
            public int Count => data.Count;
            public Variant this[Variant key]
            {
                get => data.TryGetValue(key.AsString(), out var v) ? v : default;
                set => data[key.AsString()] = value;
            }
            public bool ContainsKey(Variant key) => data.ContainsKey(key.AsString());
            public bool TryGetValue(Variant key, out Variant value) => data.TryGetValue(key.AsString(), out value);
            public IEnumerator<KeyValuePair<Variant, Variant>> GetEnumerator()
            {
                foreach (var kv in data) yield return new KeyValuePair<Variant, Variant>(kv.Key, kv.Value);
            }
            IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
        }

        public class Dictionary<TKey, TValue> : System.Collections.Generic.Dictionary<TKey, TValue> { }
        public class Array : List<Variant> { }
        // (apart from .NET's List, as Godot's own is: what the lowering has of that isn't found of this)
        public class Array<T> : IList<T>, IReadOnlyList<T>, ICollection, IDisposable
        {
            readonly List<T> data = new List<T>();
            public Array() { }
            public Array(IEnumerable<T> collection) { data.AddRange(collection); }
            public void Dispose() { }
            public T this[int index] { get => data[index]; set => data[index] = value; }
            public int Count => data.Count;
            public bool IsReadOnly => false;
            bool ICollection.IsSynchronized => false;
            object ICollection.SyncRoot => false;
            public void Add(T item) => data.Add(item);
            public void AddRange(IEnumerable<T> collection) => data.AddRange(collection);
            public void Clear() => data.Clear();
            public bool Contains(T item) => data.Contains(item);
            public void CopyTo(T[] array, int arrayIndex) => data.CopyTo(array, arrayIndex);
            void ICollection.CopyTo(System.Array array, int index) => ((ICollection)data).CopyTo(array, index);
            public int IndexOf(T item) => data.IndexOf(item);
            public void Insert(int index, T item) => data.Insert(index, item);
            public bool Remove(T item) => data.Remove(item);
            public void RemoveAt(int index) => data.RemoveAt(index);
            public Array<T> Duplicate(bool deep = false) => new Array<T>(data);
            public T PickRandom() => default;
            public void Reverse() => data.Reverse();
            public void Shuffle() { }
            public void Sort() => data.Sort();
            public IEnumerator<T> GetEnumerator() => data.GetEnumerator();
            IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
        }
    }
}
