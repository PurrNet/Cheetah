// Runtime bridge between Godot C# simulated scripts / UI and the shared /root/Purr (PurrRunner) autoload.
using System;
using System.Collections.Generic;
using Expression = System.Linq.Expressions.Expression;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>What the runner asks of the game's C# that is no node's. Called by the addon's own script of the
    /// game's assembly (csharp/PurrCSharpGlobals.cs), which the runner loads by its path; nothing a game calls.</summary>
    [System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
    public sealed class PurrGlobals
    {
        public static void DispatchGlobalEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
            => PurrGodotBridge.DispatchGlobalEvent(eventName, fields, predicted, verified);

        public static void DispatchMatchEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
            => PurrGodotBridge.DispatchMatchEvent(eventName, fields, predicted, verified);

        public static void SyncStatics(Godot.Collections.Dictionary singletons) => PurrGodotBridge.SyncStatics(singletons);

        // A runner owns its node references. Reflection and delegate caches alone are shared.
        readonly PurrGodotBridge.Presentation presentation = new PurrGodotBridge.Presentation();

        public bool RegisterSlot(int slot, Node node, long birth, long lineage,
            Godot.Collections.Dictionary compMap, Godot.Collections.Array compNodes)
            => presentation.RegisterSlot(slot, node, birth, lineage, compMap, compNodes);

        public void UnregisterSlot(int slot) => presentation.UnregisterSlot(slot);

        public void ClearLeaving() => presentation.ClearLeaving();

        public void ClearSlots() => presentation.ClearSlots();

        public void BindFields(Godot.Collections.Array names) => presentation.BindFields(names);

        public void ApplyFields(Godot.Collections.Array changes) => presentation.ApplyFields(changes);

        public void Hear(Godot.Collections.Array heard) => presentation.Hear(heard);

        public void Found(int[] slots) => presentation.Found(slots);

        public static void LoseFound() => PurrGodotBridge.LoseFound();

        public static void LoseTypes() => PurrGodotBridge.LoseTypes();

        public void DispatchAllViews() => presentation.DispatchAllViews();
    }

    internal static partial class PurrGodotBridge
    {
        internal static Node Runner()
        {
            var tree = Engine.GetMainLoop() as SceneTree;
            return tree?.Root?.GetNodeOrNull(RunnerPath);
        }

        static readonly NodePath RunnerPath = "Purr";

        static float FallbackTickDt()
        {
            int rate = Engine.PhysicsTicksPerSecond;
            return rate > 0 ? 1f / rate : 1f / 60f;
        }

        internal static float TimeScale()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "time_scale").AsSingle() : 1f;
        }

        internal static float FixedDeltaTime()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "fixed_delta_time").AsSingle() : FallbackTickDt();
        }

        internal static float DeltaTime()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "delta_time").AsSingle() : FallbackTickDt();
        }

        internal static float Time()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "time").AsSingle() : 0f;
        }

        internal static float FixedTime()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "fixed_time").AsSingle() : 0f;
        }

        internal static float UnscaledDeltaTime() => FixedDeltaTime();

        internal static float TimeSinceLevelLoad()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "time_since_level_load").AsSingle() : 0f;
        }

        internal static float UnscaledTime()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "unscaled_time").AsSingle() : 0f;
        }

        internal static int Tick()
        {
            var runner = Runner();
            return runner != null ? runner.Call("match_clock_value", "tick").AsInt32() : 0;
        }

        internal static float Dt() => FixedDeltaTime();

        internal static float T() => UnscaledTime();

        internal static string SessionRoom() => StatusText("room");

        internal static string SessionRegion() => StatusText("region");

        static string StatusText(string name)
        {
            var runner = Runner();
            if (runner == null) return "";
            var status = runner.Get("status").AsGodotDictionary();
            return status != null && status.TryGetValue(name, out var v) ? v.AsString() : "";
        }

        // Why there's no runner, and what to do: GDScript's Simulated says it for both languages (the plugin off, or no
        // autoload in a project set up without the editor)
        internal static string NoRunner() => GD.Load<Script>("res://addons/purr/runtime/simulated_only.gd").Call("no_runner").AsString();

        internal static bool SessionRequest(int kind, string text = "", int number = 0)
        {
            var runner = Runner();
            if (runner == null)
            {
                GD.PushError("Purr: Session can't reach a match, as " + NoRunner());
                return false;
            }
            return runner.Call("request", kind, text ?? "", number).AsBool();
        }

        // The same, and how it went once that's known (PurrRunner.ask). Never throws for a request that fails
        internal static Task<SessionResult> SessionRequestAsync(int kind, string text = "", int number = 0)
        {
            var runner = Runner();
            if (runner == null)
            {
                var why = "Session can't reach a match, as " + NoRunner();
                GD.PushError("Purr: " + why);
                return Task.FromResult(new SessionResult(false, DisconnectReason.Failed, why, ""));
            }
            var over = new TaskCompletionSource<SessionResult>();
            runner.Call("ask", kind, text ?? "", number, Callable.From<bool, int, string, string>((ok, reason, message, room) =>
                over.TrySetResult(new SessionResult(ok, (DisconnectReason)reason, message, ok && room == "" && kind == 2 ? SessionRoom() : room))));
            return over.Task;
        }

        internal static PlayerID[] SessionPlayers()
        {
            var runner = Runner();
            if (runner == null) return Array.Empty<PlayerID>();
            return Array.ConvertAll(runner.Get("players").AsInt64Array(), number => new PlayerID((ulong)number));
        }

        // Session's events: what C# hears of the runner's signals
        internal static Action SessionConnected;
        internal static Action<DisconnectReason, string> SessionDisconnected;
        internal static Action<string> SessionRoomChanged;
        internal static Action<PlayerID> SessionPlayerJoined, SessionPlayerLeft;
        internal static Action<bool> SessionHostChanged;
        static Node heardFrom;   // The runner whose signals these hear

        internal static void HearSession(string member)
        {
            var runner = Runner();
            if (runner == null)
            {
                GD.PushError($"Purr: Session.{member} isn't there, as " + NoRunner());
                return;
            }
            if (runner == heardFrom) return;
            heardFrom = runner;
            runner.Connect("connected", Callable.From(() => SessionConnected?.Invoke()));
            runner.Connect("disconnected", Callable.From<int, string>((reason, message) => SessionDisconnected?.Invoke((DisconnectReason)reason, message)));
            runner.Connect("room_changed", Callable.From<string>(room => SessionRoomChanged?.Invoke(room)));
            runner.Connect("player_joined", Callable.From<ulong>(player => SessionPlayerJoined?.Invoke(new PlayerID(player))));
            runner.Connect("player_left", Callable.From<ulong>(player => SessionPlayerLeft?.Invoke(new PlayerID(player))));
            runner.Connect("host_changed", Callable.From<bool>(here => SessionHostChanged?.Invoke(here)));
        }

        internal static float CorrectionSmoothing
        {
            get => Runner()?.Get("correction_smoothing").AsSingle() ?? 1f;
            set
            {
                var runner = Runner();
                if (runner == null) GD.PushError("Purr: Session.CorrectionSmoothing can't be set, as " + NoRunner());
                else runner.Set("correction_smoothing", value);
            }
        }

        // PurrRunner.LateJoiners has the project's setting first
        internal static LateJoiners? LateJoiners
        {
            get => (Runner()?.Get("late_joiners").AsInt32() ?? 0) is var how and > 0 ? (LateJoiners)(how - 1) : null;
            set
            {
                var runner = Runner();
                if (runner == null) GD.PushError("Purr: Session.LateJoiners can't be set, as " + NoRunner());
                else runner.Set("late_joiners", value is LateJoiners how ? (int)how + 1 : 0);
            }
        }

        internal static int LateJoinLimit
        {
            get => Runner()?.Get("late_join_limit").AsInt32() ?? 20;
            set
            {
                var runner = Runner();
                if (runner == null) GD.PushError("Purr: Session.LateJoinLimit can't be set, as " + NoRunner());
                else runner.Set("late_join_limit", value);
            }
        }

        internal static float JoinProgress => Runner()?.Get("status").AsGodotDictionary() is { } status
            && status.TryGetValue("join_progress", out var part) ? part.AsSingle() : 0f;

        internal static bool SeparateThread
        {
            get => Runner()?.Get("separate_thread").AsBool() ?? false;
            set
            {
                var runner = Runner();
                if (runner == null) GD.PushError("Purr: Session.SeparateThread can't be set, as " + NoRunner());
                else runner.Set("separate_thread", value);
            }
        }

        internal static void SetDesyncCheck(bool on) => Runner()?.Call("set_desync_check", on);
        internal static byte[] SaveCheckpoint()
        {
            var bytes = Runner()?.Call("save_checkpoint").AsByteArray();
            return bytes != null && bytes.Length > 0 ? bytes : null;
        }
        internal static bool LoadCheckpoint(byte[] bytes) => bytes != null && bytes.Length > 0 && (Runner()?.Call("load_checkpoint", bytes).AsBool() ?? false);
        internal static void SetTimeTravel(float seconds) => Runner()?.Call("set_time_travel", seconds);
        internal static bool Pause() => Runner()?.Call("pause").AsBool() ?? false;
        internal static bool Resume() => Runner()?.Call("resume").AsBool() ?? false;
        internal static bool Step() => Runner()?.Call("step").AsBool() ?? false;
        internal static bool ShowTick(int tick) => Runner()?.Call("show_tick", tick).AsBool() ?? false;
        internal static bool ContinueFromHere() => Runner()?.Call("continue_from_here").AsBool() ?? false;
        internal static byte[] Recording() => Runner()?.Call("recording").AsByteArray() ?? Array.Empty<byte>();
        internal static bool SaveRecording(string path) => Runner()?.Call("save_recording", path ?? "").AsBool() ?? false;
        internal static bool Replay(byte[] bytes) => bytes != null && (Runner()?.Call("replay", bytes).AsBool() ?? false);
        internal static void EndReplay() => Runner()?.Call("end_replay");
        internal static byte[] InspectPacket() => Runner()?.Call("inspect_packet").AsByteArray() ?? Array.Empty<byte>();

        internal static TravelInfo Travel()
        {
            var runner = Runner();
            if (runner == null) return default;
            var d = runner.Call("travel").AsGodotDictionary();
            if (d == null || d.Count == 0) return default;
            int Int(string k) => d.TryGetValue(k, out var v) ? v.AsInt32() : 0;
            bool Bool(string k) => d.TryGetValue(k, out var v) && v.AsBool();
            string Str(string k) => d.TryGetValue(k, out var v) ? v.AsString() : "";
            return new TravelInfo
            {
                State = Int("state"),
                First = Int("first"),
                Kept = Int("kept"),
                Last = Int("last"),
                Shown = Int("shown"),
                TickRate = Int("tick_rate"),
                Paused = Bool("paused"),
                Replaying = Bool("replaying"),
                Playing = Bool("playing"),
                Checked = Int("checked"),
                Differs = Int("differs"),
                Unreadable = Int("unreadable"),
                OtherBuild = Int("other_build"),
                Background = Bool("background"),
                Followed = Int("followed"),
                Hash = Str("hash"),
                Expected = Str("expected"),
                Got = Str("got"),
                Why = Str("why"),
                Refused = Str("refused"),
                FieldsReset = Int("fields_reset"),
                EntitiesDropped = Int("entities_dropped"),
                TasksDropped = Int("tasks_dropped"),
            };
        }

        internal static void SubmitCommand(string command, Entity? entity, object[] values)
        {
            var runner = Runner();
            if (runner == null)
            {
                GD.PushError($"Purr: can't send command `{command}`, as " + NoRunner());
                return;
            }
            var arr = new Godot.Collections.Array();
            if (values != null)
            {
                foreach (var v in values)
                    arr.Add(ToVariant(v ?? ""));
            }
            long birth = entity.HasValue ? unchecked((long)entity.Value.birth) : 0L;
            long lineage = entity.HasValue ? unchecked((long)entity.Value.lineage) : 0L;
            if (entity.HasValue && birth == 0 && lineage == 0)
            {
                GD.PushError($"Purr: can't send `{command}`, as the node it's called on isn't in the match yet, or has left it.");
                return;
            }
            runner.Call("command_raw", command, birth, lineage, arr);
        }

        // The player's input (Session.SetInput): its fields by name, as a command's struct crosses. One Dictionary an input
        // type, filled again each time
        static class GivenInput<T> where T : struct, IInput
        {
            static readonly StructInfo Info = StructInfoFor(typeof(T));
            static readonly string Name = (typeof(T).FullName ?? typeof(T).Name).Replace('+', '.');
            static Godot.Collections.Dictionary fields;

            internal static bool Give(in T input)
            {
                var runner = Runner();
                if (runner == null)
                {
                    GD.PushError($"Purr: can't set the input {typeof(T).Name}, as " + NoRunner());
                    return false;
                }
                fields ??= new Godot.Collections.Dictionary();
                object boxed = input;
                foreach (var (field, _) in Info.Fields) fields[field.Name] = ToVariant(field.GetValue(boxed));
                foreach (var property in Info.InputProperties) fields[property.Name] = ToVariant(property.GetValue(boxed));
                return runner.Call("input_raw", Name, fields).AsBool();
            }
        }

        internal static bool SetInput<T>(in T input) where T : struct, IInput => GivenInput<T>.Give(input);

        // ---- Workers (PurrTask.cs): started through the runner, and done by what it calls back ----

        internal static PurrTask<T> WorkStart<T>(string worker, string method, int priority, object[] values)
        {
            GodotObject runner = Runner();
            var game = runner?.Get("simulation").AsGodotObject();
            if (game == null || !game.Call("is_running").AsBool())
                runner = GD.Load<Script>("res://addons/purr/runtime/simulated.gd")?.Call("_worker_host").AsGodotObject();
            if (runner == null || !runner.Call("has_worker", worker).AsBool())
                throw new InvalidOperationException($"Can't start compiled [Worker] {method}. Rebuild the Cheetah game with the addon installed.");
            var given = new Godot.Collections.Array();
            if (values != null)
            {
                foreach (var v in values)
                    given.Add(ToVariant(v));
            }
            var state = new TaskState<T>();
            long work = runner.Call("work_start", worker, priority, given,
                Callable.From<long, Variant>((became, value) => WorkDone(state, method, became, value)), -2).AsInt64();
            if (work == 0)
                throw new InvalidOperationException($"{method} wasn't started: the error Godot printed before this one says why.");
            if (state.Waits)
            {
                state.workerHost = runner;
                state.work = work;
            }
            return new PurrTask<T>(state);
        }

        // What the runner says of a work once: 2 with what the worker returned, 3 with why the game refused it, 4 where
        // the game ended (one built again has started it again). The runner has ended the work by then.
        static void WorkDone<T>(TaskState<T> state, string method, long became, Variant value)
        {
            state.work = 0;
            state.workerHost = null;
            var why = became == 3 ? value.AsString() : "";
            if (became == 2)
            {
                try
                {
                    state.value = (T)FromVariant(value, typeof(T));
                    state.Finish();
                    return;
                }
                catch (Exception e) when (e is InvalidCastException || e is NullReferenceException || e is ArgumentException || e is FormatException)
                {
                    became = 3;
                    why = "the running game's worker returned another type than this code's. Build the game again.";
                }
            }
            if (became == 3)
                state.Fail(new InvalidOperationException($"{method} has no result: {why}"));
            else
                state.Abandon();
        }



        // Commands and workers share the schema's field names. Packed arrays cross whole, and an array
        // of game structs crosses as one Dictionary per element, just like a single struct argument.
        static Variant CompositeVariant(object v)
        {
            switch (v)
            {
                case byte[] a: return a;
                case int[] a: return a;
                case long[] a: return a;
                case float[] a: return a;
                case double[] a: return a;
                case Vector2[] a: return a;
                case Vector3[] a: return a;
                case Color[] a: return a;
                case List<byte> l: return l.ToArray();
                case List<int> l: return l.ToArray();
                case List<long> l: return l.ToArray();
                case List<float> l: return l.ToArray();
                case List<double> l: return l.ToArray();
                case List<Vector2> l: return l.ToArray();
                case List<Vector3> l: return l.ToArray();
                case List<Color> l: return l.ToArray();
                case System.Collections.IDictionary d:
                {
                    var map = new Godot.Collections.Dictionary();
                    foreach (System.Collections.DictionaryEntry e in d)
                        map[ToVariant(e.Key)] = ToVariant(e.Value);
                    return map;
                }
                case System.Collections.IEnumerable e:
                {
                    var list = new Godot.Collections.Array();
                    foreach (var one in e)
                        list.Add(ToVariant(one));
                    return list;
                }
            }
            var type = v.GetType();
            if (!type.IsValueType || type.IsPrimitive) return v.ToString();
            var fields = new Godot.Collections.Dictionary();
            var info = StructInfoFor(type);
            for (int i = 0; i < info.Fields.Length; i++)
                fields[info.Fields[i].Field.Name] = ToVariant(info.Fields[i].Field.GetValue(v));
            foreach (var prop in info.InputProperties)
                fields[prop.Name] = ToVariant(prop.GetValue(v));
            return fields;
        }

        // FindAll also accepts node classes, so bind the struct-only cast once per component.
        static ReadOnlySpan<T> CastBytes<T>(byte[] bytes) where T : struct => MemoryMarshal.Cast<byte, T>(bytes);

        internal static class Component<T>
        {
            internal delegate ReadOnlySpan<T> Reader(byte[] bytes);
            internal static readonly Reader Cast = (Reader)typeof(PurrGodotBridge)
                .GetMethod(nameof(CastBytes), BindingFlags.Static | BindingFlags.NonPublic)
                .MakeGenericMethod(typeof(T)).CreateDelegate(typeof(Reader));
            internal static readonly string Layout = Describe();
            internal static readonly string Name = QualifiedName(typeof(T));

            static string Describe()
            {
                var type = typeof(T);
                if (!typeof(IComponent).IsAssignableFrom(type) || !type.IsLayoutSequential ||
                    RuntimeHelpers.IsReferenceOrContainsReferences<T>()) return null;
                var fields = type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
                var parts = new List<string>();
                foreach (var f in fields)
                {
                    var t = f.FieldType;
                    string name = t == typeof(int) ? "int" : t == typeof(uint) ? "uint" :
                        t == typeof(float) ? "float" : t == typeof(byte) ? "byte" :
                        t == typeof(Vector2) ? "float2" : t == typeof(Vector3) ? "float3" :
                        t == typeof(Vector4) ? "float4" : t == typeof(Quaternion) ? "quaternion" : null;
                    if (name == null) return null;
                    parts.Add($"{f.Name}:{name}@{Marshal.OffsetOf(type, f.Name)}");
                }
                parts.Sort(StringComparer.Ordinal);
                return Marshal.SizeOf(type) + "/" + string.Join(",", parts);
            }
        }

        internal static Found<T> FindAll<T>()
        {
            if (typeof(T).IsValueType)
            {
                var runner = Runner();
                if (runner == null) return default;
                var layout = Component<T>.Layout;
                if (layout == null)
                    throw new InvalidOperationException($"Match.FindAll<{typeof(T).Name}>() needs a sequential IComponent with numeric or vector fields. Project other values in simulated code.");
                if (!Struct<T>.Ask(out var match) || !Struct<T>.Type.Alike)
                {
                    // No match yet, no such component, or one laid out otherwise, which the runner says
                    using var none = runner.Call("_component_bytes", Component<T>.Name, typeof(T).Name, layout);
                    return new Found<T>(none.AsByteArray(), 0);
                }
                using var result = match.Call(Asks.Bytes, Struct<T>.Type.Id, -1);
                return new Found<T>(result.AsByteArray(), match.Call(Asks.Frames).AsInt64());
            }
            var tree = Engine.GetMainLoop() as SceneTree;
            var root = tree?.CurrentScene;
            var known = root != null ? FoundIn<T>(root) : null;
            if (known != null) return new Found<T>(known);
            var list = new List<T>();
            if (root != null)
            {
                Collect(root, list);
                // A node kept across scene changes (Reparent(GetTree().Root)) is the match's beside the current scene
                var top = tree.Root;
                for (int i = 0; i < top.GetChildCount(); i++)
                {
                    var n = top.GetChild(i);
                    if (n != root && n is ISimulatedNode)
                        Collect(n, list);
                }
            }
            return new Found<T>(list.ToArray());
        }

        // Whose rows FindAll gave: (birth, lineage) of each, asked of the match once a frame
        static class Rows<T>
        {
            internal static int Of;     // Counted as `types`
            internal static long Frame;
            internal static long[] Entities;
        }

        internal static Entity EntityOf<T>(int i, long frame)
        {
            if (!Struct<T>.Ask(out var match) || match.Call(Asks.Frames).AsInt64() != frame)
                throw new InvalidOperationException($"FindAll<{typeof(T).Name}>().Entity({i}) was called in a later frame. Call it in the frame FindAll ran in.");
            if (Rows<T>.Frame != frame || Rows<T>.Of != types)
            {
                using var entities = match.Call(Asks.Entities, Struct<T>.Type.Id);
                Rows<T>.Entities = entities.AsInt64Array();
                Rows<T>.Frame = frame;
                Rows<T>.Of = types;
            }
            return new Entity(unchecked((ulong)Rows<T>.Entities[2 * i]), unchecked((ulong)Rows<T>.Entities[2 * i + 1]));
        }

        static void Collect<T>(Node node, List<T> list)
        {
            if (node == null) return;
            if (node is T match && (!(node is ISimulatedNode sim) || sim.Alive))
                list.Add(match);
            int count = node.GetChildCount();
            for (int i = 0; i < count; i++)
                Collect(node.GetChild(i), list);
        }

        // ---- Reflection-cached [View] and [On<T>, Local] dispatch for C# nodes ----

        // A plan is shared by all nodes of a script. Only nodes on the same entity
        // can supply arguments. A nested simulated body is a separate entity.
        sealed class StaticView
        {
            readonly MethodInfo method;
            readonly Type[] types;
            readonly object[] args;
            readonly Action<object[]> fastInvoke;
            readonly List<Type> with = new List<Type>();
            readonly List<Type> without = new List<Type>();
            readonly bool? owned;
            // One that waits (`async PurrTask`) isn't called again until it is done: for each node where it runs for
            // each, and once where it takes nothing
            readonly bool waits;
            readonly ConditionalWeakTable<Node, TaskState> began;
            TaskState once;

            public bool PerEntity => types.Length != 0 || with.Count != 0;

            public StaticView(MethodInfo method)
            {
                this.method = method;
                var ps = method.GetParameters();
                bool hasByRef = false;
                types = new Type[ps.Length];
                for (int i = 0; i < ps.Length; i++)
                {
                    if (ps[i].ParameterType.IsByRef)
                    {
                        hasByRef = true;
                        types[i] = ps[i].ParameterType.GetElementType();
                    }
                    else
                    {
                        types[i] = ps[i].ParameterType;
                    }
                }
                args = new object[types.Length];
                waits = method.ReturnType == typeof(PurrTask);
                if (waits) began = new ConditionalWeakTable<Node, TaskState>();
                else if (!hasByRef && method.ReturnType == typeof(void) && !method.IsGenericMethod)
                    fastInvoke = BindStaticVoid(method, types);
                foreach (var a in method.GetCustomAttributesData())
                {
                    var t = a.AttributeType;
                    if (t == typeof(WithOwnershipAttribute)) owned = true;
                    if (t == typeof(WithoutOwnershipAttribute)) owned = false;
                    if (t == typeof(WithAttribute)) with.Add((Type)a.ConstructorArguments[0].Value);
                    if (t == typeof(WithoutAttribute)) without.Add((Type)a.ConstructorArguments[0].Value);
                    if (!t.IsGenericType) continue;
                    if (t.GetGenericTypeDefinition() == typeof(WithAttribute<>)) with.Add(t.GetGenericArguments()[0]);
                    if (t.GetGenericTypeDefinition() == typeof(WithoutAttribute<>)) without.Add(t.GetGenericArguments()[0]);
                }
            }

            static Action<object[]> BindStaticVoid(MethodInfo method, Type[] types)
            {
                if (!RuntimeFeature.IsDynamicCodeSupported) return null;
                try
                {
                    var values = Expression.Parameter(typeof(object[]));
                    var args = new Expression[types.Length];
                    for (int i = 0; i < types.Length; i++)
                        args[i] = Expression.Convert(Expression.ArrayIndex(values, Expression.Constant(i)), types[i]);
                    return Expression.Lambda<Action<object[]>>(Expression.Call(method, args), values).Compile();
                }
                catch (NotSupportedException) { return null; }
            }

            static bool CanBind(Type type, Type root) => type == typeof(Entity) ||
                type.IsAssignableFrom(root) || typeof(SimulatedComponent).IsAssignableFrom(type);

            public bool Matches(Type root)
            {
                foreach (var t in types) if (!CanBind(t, root)) return false;
                foreach (var t in with) if (!CanBind(t, root)) return false;
                return true;
            }

            static Node Find(Type type, Node root, Node[] comps)
            {
                if (type.IsInstanceOfType(root)) return root;
                if (!typeof(SimulatedComponent).IsAssignableFrom(type)) return null;
                if (comps != null)
                {
                    for (int i = 0; i < comps.Length; i++)
                    {
                        var c = comps[i];
                        if (c != null && GodotObject.IsInstanceValid(c) && type.IsInstanceOfType(c)) return c;
                    }
                }
                // A component on a plain node's entity (Carrier): the others are beside it
                if (root is SimulatedComponent && Carrier(root) is Node up) root = up;
                for (int i = 0, count = root.GetChildCount(); i < count; i++)
                {
                    var child = root.GetChild(i);
                    if (child is SimulatedComponent && type.IsInstanceOfType(child)) return child;
                }
                return null;
            }

            // Whether the node is one the view runs for, with what it takes of it in `args`
            bool Meets(Node node, Node[] comps)
            {
                var script = (ISimulatedNode)node;
                if (owned.HasValue && owned.Value != script.IsOwner) return false;
                foreach (var t in with) if (Find(t, node, comps) == null) return false;
                foreach (var t in without) if (Find(t, node, comps) != null) return false;
                for (int i = 0; i < types.Length; i++)
                {
                    args[i] = types[i] == typeof(Entity) ? (object)script.Entity : Find(types[i], node, comps);
                    if (args[i] == null) return false;
                }
                return true;
            }

            public void Invoke(Node node, bool first, Node[] comps = null)
            {
                bool each = PerEntity;
                if (!each && !first) return;
                try
                {
                    bool meets = Meets(node, comps);
                    if (waits)
                    {
                        TaskState waiting = once;
                        if (each) began.TryGetValue(node, out waiting);
                        if (waiting != null && waiting.Waits)
                        {
                            if (!each || meets && waiting.Owned) return;
                            waiting.Abandon(); // A node it no longer meets, or one that shows another entity now
                        }
                    }
                    if (!meets) return;
                    if (!waits && fastInvoke != null)
                    {
                        fastInvoke(args);
                        return;
                    }
                    var returned = method.Invoke(null, args);
                    if (!waits) return;
                    var task = Began(returned, each ? node : null);
                    if (!each) once = task;
                    else if (task != null) began.AddOrUpdate(node, task);
                    else began.Remove(node);
                }
                finally { Array.Clear(args, 0, args.Length); }
            }
        }

        static readonly Dictionary<Assembly, List<StaticView>> AssemblyViews = new Dictionary<Assembly, List<StaticView>>();

        static List<StaticView> ViewsIn(Assembly assembly)
        {
            if (AssemblyViews.TryGetValue(assembly, out var views)) return views;
            views = new List<StaticView>();
            Type[] types;
            try { types = assembly.GetTypes(); }
            catch (ReflectionTypeLoadException e) { types = e.Types; }
            foreach (var type in types)
            {
                if (type == null || type.ContainsGenericParameters) continue;
                foreach (var method in type.GetMethods(BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (method.IsDefined(typeof(ViewAttribute), false) && !method.IsDefined(typeof(NativeAttribute), false))
                        views.Add(new StaticView(method));
            }
            AssemblyViews[assembly] = views;
            return views;
        }

        sealed class NodeDispatchInfo
        {
            public readonly List<StaticView> StaticViews = new List<StaticView>();
            public bool HasPerEntityStatic;
            public readonly List<Func<Node, object>> Views = new List<Func<Node, object>>();
            public bool Waits; // One of Views is `async PurrTask`
            public readonly Dictionary<string, List<(LocalMethod Method, Type EventType, bool Verified, bool TakesEvent)>> LocalHandlers
                = new Dictionary<string, List<(LocalMethod, Type, bool, bool)>>(StringComparer.Ordinal);
            public readonly Dictionary<string, List<(LocalMethod Method, Type FieldType, int ParamCount, bool Verified)>> LocalChangedHandlers
                = new Dictionary<string, List<(LocalMethod, Type, int, bool)>>(StringComparer.Ordinal);
            public readonly Dictionary<string, FieldInfo> Fields = new Dictionary<string, FieldInfo>(StringComparer.Ordinal);
            public readonly Dictionary<string, PropertyInfo> Props = new Dictionary<string, PropertyInfo>(StringComparer.Ordinal);
            public readonly Dictionary<string, Setter> Setters = new Dictionary<string, Setter>(StringComparer.Ordinal);
            public readonly Dictionary<(string, int), ListSetter> ListSetters = new Dictionary<(string, int), ListSetter>();
        }

        static Func<Node, object> BindView(MethodInfo method)
        {
            if (RuntimeFeature.IsDynamicCodeSupported && !method.ContainsGenericParameters)
            {
                try
                {
                    var node = Expression.Parameter(typeof(Node));
                    var call = Expression.Call(Expression.Convert(node, method.DeclaringType), method);
                    Expression body = method.ReturnType == typeof(void)
                        ? Expression.Block(call, Expression.Constant(null, typeof(object)))
                        : Expression.Convert(call, typeof(object));
                    return Expression.Lambda<Func<Node, object>>(body, node).Compile();
                }
                catch (NotSupportedException) { }
            }
            return node => method.Invoke(node, null);
        }

        // A node's local handler, handed up to two values that are made already, those its parameters don't take left null
        sealed class LocalMethod
        {
            delegate void Bound(Node node, object first, object second);

            public readonly MethodInfo Method;
            readonly Type given;   // What each parameter is handed. One declared as something else is left to reflection to convert.
            readonly int taken;    // How many it has
            Bound bound;
            int calls;

            public LocalMethod(MethodInfo method, Type given)
            {
                Method = method;
                this.given = given;
                taken = method.GetParameters().Length;
            }

            public void Call(Node node, object first, object second)
            {
                if (bound == null && RuntimeFeature.IsDynamicCodeSupported && ++calls == CompileAfter) bound = Compile();
                if (bound != null)
                {
                    bound(node, first, second);
                    return;
                }
                Method.Invoke(node, taken == 0 ? null : taken == 1 ? new[] { first } : new[] { first, second });
            }

            Bound Compile()
            {
                var parameters = Method.GetParameters();
                if (Method.ContainsGenericParameters || parameters.Length > 2 || !Array.TrueForAll(parameters, p => p.ParameterType == given)) return null;
                try
                {
                    var node = Expression.Parameter(typeof(Node));
                    var values = new[] { Expression.Parameter(typeof(object)), Expression.Parameter(typeof(object)) };
                    var args = new Expression[parameters.Length];
                    for (int i = 0; i < args.Length; i++)
                        args[i] = given.IsValueType && Nullable.GetUnderlyingType(given) == null
                            ? Expression.Condition(Expression.ReferenceEqual(values[i], Expression.Constant(null)), Expression.Default(given), Expression.Convert(values[i], given))
                            : Expression.Convert(values[i], given);
                    var call = Expression.Call(Expression.Convert(node, Method.DeclaringType), Method, args);
                    return Expression.Lambda<Bound>(Expression.Block(typeof(void), call), node, values[0], values[1]).Compile();
                }
                catch (NotSupportedException) { return null; }
            }
        }

        // Bind only fields actually delivered by the match. Compiling all the engine's inherited
        // properties on the first frame costs more than the fields a typical script synchronizes.
        delegate void Setter(Node node, Variant value, Presentation presentation);
        static readonly Setter Ignore = static (_, _, _) => { };

        // A collision shape simulated code can reach is no simulated node: it's shown the match's `disabled`, and where the
        // game's code moves or resizes one its place and its Shape's sizes
        static readonly NodeDispatchInfo Shape = new NodeDispatchInfo
        {
            Setters =
            {
                ["disabled"] = SwitchShape, ["position"] = PlaceShape, ["size"] = SizeShape("size"), ["radius"] = SizeShape("radius"),
                ["height"] = SizeShape("height"), ["a"] = SizeShape("a"), ["b"] = SizeShape("b"),
            }
        };

        // Nor is any other node with no script, such as a RigidBody3D: it's shown its `ProcessMode` alone
        static readonly NodeDispatchInfo Plain = new NodeDispatchInfo { Setters = { ["process_mode"] = TurnNode } };

        // ...and an obstacle, a region or a link of the ground or a layer of tiles what the match has of it, by the runner
        static readonly NodeDispatchInfo Ground = new NodeDispatchInfo
        {
            Setters = { ["shape"] = ShowGround("shape"), ["enabled"] = ShowGround("enabled"), ["collision_enabled"] = ShowGround("collision_enabled"), ["navigation_layers"] = ShowGround("navigation_layers"), ["info"] = ShowGround("info"), ["process_mode"] = TurnNode }
        };

        const string Obstacle = "Godot.NavigationObstacle"; // The component

        static Setter ShowGround(string field) => (node, value, presentation) => Runner()?.Call("_show_ground", node, field, value);

        static bool IsShape(Node node) => node is CollisionShape3D or CollisionShape2D or CollisionPolygon2D;

        static void SwitchShape(Node node, Variant value, Presentation presentation)
        {
            if (node is CollisionShape3D deep) deep.Disabled = value.AsBool();
            else if (node is CollisionShape2D flat) flat.Disabled = value.AsBool();
            else if (node is CollisionPolygon2D polygon) polygon.Disabled = value.AsBool();
        }

        static void PlaceShape(Node node, Variant value, Presentation presentation)
        {
            if (node is Node3D deep) deep.Position = value.AsVector3();
            else if (node is Node2D flat) flat.Position = value.AsVector2();
        }

        // A member of its Shape, where the Shape it has is of a class with one
        static Setter SizeShape(string member) => (node, value, presentation) =>
        {
            switch (node is CollisionShape3D deep ? deep.Shape : node is CollisionShape2D flat ? (Resource)flat.Shape : null)
            {
                case BoxShape3D box when member == "size": box.Size = value.AsVector3(); break;
                case SphereShape3D ball when member == "radius": ball.Radius = value.AsSingle(); break;
                case CapsuleShape3D pill when member == "radius": pill.Radius = value.AsSingle(); break;
                case CapsuleShape3D pill when member == "height": pill.Height = value.AsSingle(); break;
                case CylinderShape3D can when member == "radius": can.Radius = value.AsSingle(); break;
                case CylinderShape3D can when member == "height": can.Height = value.AsSingle(); break;
                case RectangleShape2D box when member == "size": box.Size = value.AsVector2(); break;
                case CircleShape2D ball when member == "radius": ball.Radius = value.AsSingle(); break;
                case CapsuleShape2D pill when member == "radius": pill.Radius = value.AsSingle(); break;
                case CapsuleShape2D pill when member == "height": pill.Height = value.AsSingle(); break;
                case SegmentShape2D line when member == "a": line.A = value.AsVector2(); break;
                case SegmentShape2D line when member == "b": line.B = value.AsVector2(); break;
            }
        };

        // `Node.ProcessMode`, which the match has as a component of the node (packages/godot/process.purr)
        static void TurnNode(Node node, Variant value, Presentation presentation) => node.ProcessMode = (Node.ProcessModeEnum)value.AsInt32();

        static Setter BindSetter(NodeDispatchInfo info, string name)
        {
            info.Fields.TryGetValue(name, out var field);
            info.Props.TryGetValue(name, out var prop);
            Type type = field?.FieldType ?? prop?.PropertyType;
            if (type == null && name == "process_mode") return TurnNode;
            if (type == null || typeof(Resource).IsAssignableFrom(type) || Unmade(type)) return Ignore;
            if (RuntimeFeature.IsDynamicCodeSupported && field?.IsInitOnly != true)
            {
                // Keep scalar writes unboxed. The shared conversion handles collections and references.
                string read = type == typeof(int) || type.IsEnum ? nameof(Variant.AsInt32)
                    : type == typeof(float) ? nameof(Variant.AsSingle)
                    : type == typeof(bool) ? nameof(Variant.AsBool)
                    : type == typeof(long) ? nameof(Variant.AsInt64)
                    : type == typeof(Vector2) ? nameof(Variant.AsVector2)
                    : type == typeof(Vector3) ? nameof(Variant.AsVector3)
                    : type == typeof(string) ? nameof(Variant.AsString)
                    : null;
                if (read != null)
                {
                    try
                    {
                        var node = Expression.Parameter(typeof(Node));
                        var val = Expression.Parameter(typeof(Variant));
                        MemberInfo member = (MemberInfo)field ?? prop;
                        var target = Expression.MakeMemberAccess(Expression.Convert(node, member.DeclaringType), member);
                        Expression converted = Expression.Call(val, read, null);
                        if (type.IsEnum) converted = Expression.Convert(converted, type);
                        return Expression.Lambda<Setter>(Expression.Assign(target, converted), node, val,
                            Expression.Parameter(typeof(Presentation))).Compile();
                    }
                    catch (NotSupportedException) { }
                }
            }
            return (node, value, presentation) =>
            {
                object converted = FromVariant(value, type, presentation);
                if (converted == null ? type.IsValueType : !type.IsInstanceOfType(converted)) return;
                if (field != null) field.SetValue(node, converted);
                else prop.SetValue(node, converted);
            };
        }

        // What there is no way to make of the match's value yet: one of a family of classes (a state, whose class the match's
        // value names by a number), a queue, a stack, a grid, and a collection of them. Such a field keeps what it was made
        // with, as Unity's does, and the build says so where plain code reads it (PCS0601:
        // compiler/csharp/Lowering/Lowerer.Identity.Unshown.cs).
        static bool Unmade(Type type)
        {
            if (type.IsArray) return type.GetArrayRank() > 1 || Unmade(type.GetElementType());
            if (type.IsValueType || type == typeof(string) || type.Assembly == typeof(GodotObject).Assembly || typeof(GodotObject).IsAssignableFrom(type)) return false;
            var generic = type.IsGenericType ? type.GetGenericTypeDefinition() : null;
            if (generic == typeof(List<>) || generic == typeof(HashSet<>) || generic == typeof(Dictionary<,>)) return Array.Exists(type.GetGenericArguments(), Unmade);
            if (!UnmadeClasses.TryGetValue(type, out bool unmade))
                UnmadeClasses[type] = unmade = type.Assembly == typeof(object).Assembly || typeof(System.Collections.IEnumerable).IsAssignableFrom(type) || IsOfFamily(type);
            return unmade;
        }

        static readonly Dictionary<Type, bool> UnmadeClasses = new Dictionary<Type, bool>();

        // Whether a class of the game's shares a base class or an interface of the game's with others, or could
        static bool IsOfFamily(Type type) =>
            type.IsAbstract || type.BaseType != typeof(object) || Array.Exists(type.GetInterfaces(), i => i.Assembly == type.Assembly)
            || Array.Exists(type.Assembly.GetTypes(), other => other.BaseType == type);

        static void SetField(NodeDispatchInfo info, Node node, string name, Variant value, Presentation presentation)
        {
            if (!info.Setters.TryGetValue(name, out var setter))
                info.Setters[name] = setter = BindSetter(info, name);
            setter(node, value, presentation);
        }

        struct SlotEntry
        {
            public Node Node;
            public NodeDispatchInfo NodeInfo;
            public ulong Birth;
            public ulong Lineage;
            public Dictionary<string, (Node Node, NodeDispatchInfo Info)> CompsByName;
            public Node[] Comps;
            public ViewEntry LastView;
        }

        sealed class ViewEntry
        {
            public int Slot;
            public int Order;
            public Node Node;
            public Node[] Comps;
            public NodeDispatchInfo Info;
            public bool RunsStatic;
            public bool HasPerNode;
            public int Index;
            public ViewEntry Previous;
        }

        internal sealed partial class Presentation
        {
            // The running game's, which knows the node of each entity an event names
            internal static Presentation Shown;

            internal Presentation() => Shown = this;

            SlotEntry[] Slots = Array.Empty<SlotEntry>();
            readonly Dictionary<(ulong, ulong), int> SlotOf = new Dictionary<(ulong, ulong), int>();
            readonly Dictionary<(ulong, ulong), Node> LeavingByEntity = new Dictionary<(ulong, ulong), Node>();
            readonly List<ViewEntry> ActiveViews = new List<ViewEntry>();
            bool ActiveViewsDirty;

            // Unlink only this slot's views. Re-sort once after all arrivals and departures.
            void RemoveActiveViewsForSlot(int slot)
            {
                for (var e = Slots[slot].LastView; e != null; e = e.Previous)
                {
                    var last = ActiveViews[ActiveViews.Count - 1];
                    ActiveViews[e.Index] = last;
                    last.Index = e.Index;
                    ActiveViews.RemoveAt(ActiveViews.Count - 1);
                    ActiveViewsDirty = true;
                }
                Slots[slot].LastView = null;
            }

            bool TryAddViewEntry(int slot, int order, Node n, Node[] comps)
            {
                if (n == null || !(n is ISimulatedNode)) return false;
                var info = InfoFor(n.GetType());
                bool runsStatic = !(n is SimulatedComponent) || (Carrier(n) is Node up && FirstComponent(up) == n);
                bool hasPerNode = info.Views.Count > 0 || (runsStatic && info.HasPerEntityStatic);
                if (!hasPerNode && !(runsStatic && info.StaticViews.Count > 0)) return false;
                var entry = new ViewEntry
                {
                    Slot = slot,
                    Order = order,
                    Node = n,
                    Comps = comps,
                    Info = info,
                    RunsStatic = runsStatic,
                    HasPerNode = hasPerNode,
                    Index = ActiveViews.Count,
                    Previous = Slots[slot].LastView,
                };
                Slots[slot].LastView = entry;
                ActiveViews.Add(entry);
                ActiveViewsDirty = true;
                return true;
            }

            internal bool RegisterSlot(int slot, Node node, long birth, long lineage,
                Godot.Collections.Dictionary compMap, Godot.Collections.Array compNodes)
            {
                if (slot < 0) return false;
                if (slot >= Slots.Length)
                {
                    int next = Slots.Length == 0 ? 32 : Slots.Length * 2;
                    while (next <= slot) next *= 2;
                    Array.Resize(ref Slots, next);
                }
                RemoveActiveViewsForSlot(slot);
                ref var prev = ref Slots[slot];
                if (prev.Node != null && (prev.Birth != 0UL || prev.Lineage != 0UL))
                {
                    var prevKey = (prev.Birth, prev.Lineage);
                    if (SlotOf.TryGetValue(prevKey, out int cur) && cur == slot)
                        SlotOf.Remove(prevKey);
                }

                Dictionary<string, (Node Node, NodeDispatchInfo Info)> compsByName = null;
                if (compMap != null && compMap.Count > 0)
                {
                    compsByName = new Dictionary<string, (Node, NodeDispatchInfo)>(compMap.Count, StringComparer.Ordinal);
                    foreach (var kv in compMap)
                    {
                        if (kv.Value.AsGodotObject() is Node cn && GodotObject.IsInstanceValid(cn))
                            compsByName[kv.Key.AsString()] = (cn, InfoFor(cn.GetType()));
                    }
                }
                Node[] cnodes = null;
                if (compNodes != null && compNodes.Count > 0)
                {
                    cnodes = new Node[compNodes.Count];
                    for (int i = 0; i < compNodes.Count; i++)
                        cnodes[i] = compNodes[i].AsGodotObject() as Node;
                }

                var nodeInfo = node is ISimulatedNode ? InfoFor(node.GetType()) : IsShape(node) ? Shape : node is NavigationObstacle3D or NavigationRegion3D or NavigationLink3D or TileMapLayer ? Ground : Plain;
                ulong ub = unchecked((ulong)birth);
                ulong ul = unchecked((ulong)lineage);
                Slots[slot] = new SlotEntry
                {
                    Node = node,
                    NodeInfo = nodeInfo,
                    Birth = ub,
                    Lineage = ul,
                    CompsByName = compsByName,
                    Comps = cnodes,
                };
                if (node != null && (ub != 0UL || ul != 0UL))
                    SlotOf[(ub, ul)] = slot;

                bool anyViews = TryAddViewEntry(slot, 0, node, cnodes);
                if (cnodes != null)
                {
                    for (int i = 0; i < cnodes.Length; i++)
                        anyViews |= TryAddViewEntry(slot, i + 1, cnodes[i], cnodes);
                }
                return anyViews;
            }

            internal void UnregisterSlot(int slot)
            {
                if ((uint)slot < (uint)Slots.Length)
                {
                    ref var entry = ref Slots[slot];
                    if (entry.Node != null && (entry.Birth != 0UL || entry.Lineage != 0UL))
                    {
                        var key = (entry.Birth, entry.Lineage);
                        if (SlotOf.TryGetValue(key, out int cur) && cur == slot)
                            SlotOf.Remove(key);
                        LeavingByEntity[key] = entry.Node;
                    }
                    RemoveActiveViewsForSlot(slot);
                    entry = default;
                }
            }

            internal void ClearLeaving() => LeavingByEntity.Clear();

            internal void ClearSlots()
            {
                Array.Clear(Slots, 0, Slots.Length);
                SlotOf.Clear();
                LeavingByEntity.Clear();
                ActiveViews.Clear();
                ActiveViewsDirty = false;
            }

            (string Component, string Field)[] fields = Array.Empty<(string, string)>();

            internal void BindFields(Godot.Collections.Array names)
            {
                fields = new (string, string)[names.Count / 2];
                for (int i = 0; i < fields.Length; i++)
                {
                    using var component = names[2 * i];
                    using var field = names[2 * i + 1];
                    fields[i] = (component.AsString(), field.AsString());
                }
            }

            // Packed records are in the same order as named writes. A list of plain values follows its record: what
            // its elements are, how many bytes, and the bytes. Values that need the full Godot conversion (including
            // node references) stay in the array after the records.
            void ApplyPacked(ReadOnlySpan<int> words, Godot.Collections.Array changes)
            {
                // A setter can make a first FindAll request and change the next packet's selection.
                var bindings = fields;
                for (int i = 0; i + 3 < words.Length; i += 4)
                {
                    int slot = words[i], index = words[i + 1], kind = words[i + 2], bits = words[i + 3];
                    var list = kind == 3 ? words.Slice(i + 4, bits) : default;
                    i += list.Length;
                    if ((uint)slot >= (uint)Slots.Length || (uint)index >= (uint)bindings.Length) continue;
                    ref var entry = ref Slots[slot];
                    ref var field = ref bindings[index];
                    Node node = entry.Node;
                    NodeDispatchInfo info = entry.NodeInfo;
                    if (entry.CompsByName != null && entry.CompsByName.TryGetValue(field.Component, out var comp))
                        (node, info) = comp;
                    if (info != Ground && field.Component == Obstacle) continue; // (one that code gave another node)
                    if (info == null || !GodotObject.IsInstanceValid(node)) continue;
                    try
                    {
                        if (kind == 3)
                        {
                            SetList(info, node, field.Field, list[0], MemoryMarshal.AsBytes(list.Slice(2)).Slice(0, list[1]), this);
                            continue;
                        }
                        using Variant value = kind switch
                        {
                            1 => (Variant)bits,
                            2 => (Variant)BitConverter.Int32BitsToSingle(bits),
                            _ => changes[bits],
                        };
                        SetField(info, node, field.Field, value, this);
                    }
                    catch (Exception ex) { GD.PushError($"Purr: could not set {node.GetType().Name}.{field.Field}: {ex}"); }
                }
            }

            internal void ApplyFields(Godot.Collections.Array changes)
            {
                int n = changes?.Count ?? 0;
                if (n == 0) return;
#if NET8_0_OR_GREATER
                // The managed indexer wraps a packed Variant and Obj copies its data into an int[].
                // Borrow the first element from the nonempty array only to acquire a separate
                // packed-array reference. It keeps the span valid even if a setter reenters Godot.
                using var owner = Godot.NativeInterop.VariantUtils.CreateFromArray(changes);
                unsafe
                {
                    ref readonly var first = ref owner.Array.Elements[0];
                    if (first.Type == Variant.Type.PackedInt32Array)
                    {
                        using var packed = Godot.NativeInterop.NativeFuncs.godotsharp_variant_as_packed_int32_array(in first);
                        ApplyPacked(new ReadOnlySpan<int>(packed.Buffer, packed.Size), changes);
                        return;
                    }
                }
#else
                // The compiler's Godot stubs already hold the original managed array.
                using var first = changes[0];
                if (first.Obj is int[] words)
                {
                    ApplyPacked(words, changes);
                    return;
                }
#endif
                var slots = Slots;
                for (int i = 0; i + 3 < n; i += 4)
                {
                    int slot = changes[i].AsInt32();
                    if ((uint)slot >= (uint)slots.Length) continue;
                    ref var entry = ref slots[slot];
                    Node target = entry.Node;
                    NodeDispatchInfo info = entry.NodeInfo;
                    if (entry.CompsByName != null)
                    {
                        using var vComp = changes[i + 1];
                        string compName = vComp.AsString();
                        if (entry.CompsByName.TryGetValue(compName, out var cinfo))
                        {
                            target = cinfo.Node;
                            info = cinfo.Info;
                        }
                    }
                    if (target == null || info == null || !GodotObject.IsInstanceValid(target)) continue;
                    using var vField = changes[i + 2];
                    string fname = vField.AsString();
                    if (string.IsNullOrEmpty(fname)) continue;
                    if (info != Ground && fname == "shape" && changes[i + 1].AsString() == Obstacle) continue;
                    using var val = changes[i + 3];
                    try { SetField(info, target, fname, val, this); }
                    catch (Exception ex) { GD.PushError($"Purr: could not set {target.GetType().Name}.{fname}: {ex}"); }
                }
            }

            internal void DispatchAllViews()
            {
                if (ActiveViews.Count == 0) return;
                if (ActiveViewsDirty)
                {
                    ActiveViews.Sort(static (a, b) => a.Slot != b.Slot ? a.Slot.CompareTo(b.Slot) : a.Order.CompareTo(b.Order));
                    for (int i = 0; i < ActiveViews.Count; i++) ActiveViews[i].Index = i;
                    ActiveViewsDirty = false;
                }
                bool first = true;
                for (int i = 0; i < ActiveViews.Count; i++)
                {
                    var e = ActiveViews[i];
                    if (e.Node == null || !GodotObject.IsInstanceValid(e.Node)) continue;
                    if (e.HasPerNode || first)
                    {
                        try { DispatchViews(e.Node, e.Info, first, e.RunsStatic, e.Comps); }
                        catch (Exception ex) { GD.PushError($"Purr: [View] on {e.Node.GetType().Name} failed: {ex}"); }
                    }
                    first = false;
                }
            }

            internal Node Resolve(ulong birth, ulong lineage)
            {
                if (birth == 0UL && lineage == 0UL) return null;
                var key = (birth, lineage);
                if (SlotOf.TryGetValue(key, out int slot) && GodotObject.IsInstanceValid(Slots[slot].Node)) return Slots[slot].Node;
                if (LeavingByEntity.TryGetValue(key, out var node) && GodotObject.IsInstanceValid(node)) return node;
                var runner = Runner();
                if (runner == null) return null;
                using var found = runner.Call("_node_of_ids", unchecked((long)birth), unchecked((long)lineage));
                return found.Obj as Node;
            }
        }

        static readonly Dictionary<Type, NodeDispatchInfo> Cache = new Dictionary<Type, NodeDispatchInfo>();
        static readonly Dictionary<string, StringName> ListenerGroups = new Dictionary<string, StringName>(StringComparer.Ordinal);

        // The scene tree owns membership, including cleanup if a node is freed at shutdown.
        // One group per event, even when a node hears both predicted and confirmed deliveries.
        internal static void Listen(Node node, bool alive)
        {
            LoseFound();
            foreach (var name in InfoFor(node.GetType()).LocalHandlers.Keys)
            {
                if (!ListenerGroups.TryGetValue(name, out var group))
                    ListenerGroups[name] = group = new StringName("_purr_local_" + name);
                if (alive) node.AddToGroup(group);
                else node.RemoveFromGroup(group);
            }
        }

        static NodeDispatchInfo InfoFor(Type type)
        {
            if (Cache.TryGetValue(type, out var info)) return info;
            info = new NodeDispatchInfo();
            foreach (var view in ViewsIn(type.Assembly))
            {
                if (!view.Matches(type)) continue;
                info.StaticViews.Add(view);
                info.HasPerEntityStatic |= view.PerEntity;
            }
            // Its lines that follow its fields run before its views, as a view reads what they set
            if (typeof(IShownKept).IsAssignableFrom(type))
                info.Views.Add(ShowKept);
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            foreach (var m in type.GetMethods(flags))
            {
                if (m.GetCustomAttribute<ViewAttribute>() != null && m.GetCustomAttribute<NativeAttribute>() == null && m.GetParameters().Length == 0)
                {
                    info.Views.Add(BindView(m));
                    info.Waits |= m.ReturnType == typeof(PurrTask);
                }
                if (m.GetCustomAttribute<LocalAttribute>() != null)
                {
                    bool verified = m.GetCustomAttribute<VerifiedAttribute>() != null;
                    var onChanged = m.GetCustomAttribute<OnChangedAttribute>();
                    if (onChanged != null && !string.IsNullOrEmpty(onChanged.Field))
                    {
                        Type ownerType = null;
                        Type fieldType = null;
                        for (var cur = type; cur != null && cur != typeof(Node) && cur != typeof(object); cur = cur.BaseType)
                        {
                            const BindingFlags ff = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
                            var fi = cur.GetField(onChanged.Field, ff);
                            if (fi != null) { ownerType = cur; fieldType = fi.FieldType; break; }
                            var pi = cur.GetProperty(onChanged.Field, ff);
                            if (pi != null) { ownerType = cur; fieldType = pi.PropertyType; break; }
                        }
                        if (ownerType != null && fieldType != null)
                        {
                            string shortKey = ShortName(QualifiedName(ownerType)) + "." + onChanged.Field;
                            if (!info.LocalChangedHandlers.TryGetValue(shortKey, out var clist))
                                info.LocalChangedHandlers[shortKey] = clist = new List<(LocalMethod, Type, int, bool)>();
                            clist.Add((new LocalMethod(m, fieldType), fieldType, m.GetParameters().Length, verified));
                        }
                    }
                    foreach (var attr in m.GetCustomAttributes(false))
                    {
                        var at = attr.GetType();
                        if (!at.IsGenericType || at.GetGenericTypeDefinition() != typeof(OnAttribute<>)) continue;
                        var et = at.GetGenericArguments()[0];
                        string key = et.Name;
                        if (!info.LocalHandlers.TryGetValue(key, out var list))
                            info.LocalHandlers[key] = list = new List<(LocalMethod, Type, bool, bool)>();
                        var parameters = m.GetParameters();
                        bool takesEvent = parameters.Length > 0;
                        list.Add((new LocalMethod(m, et), et, verified || takesEvent && parameters[0].IsDefined(typeof(VerifiedAttribute), false), takesEvent));
                    }
                }
            }
            for (var cur = type; cur != null && cur != typeof(Node) && cur != typeof(object); cur = cur.BaseType)
            {
                const BindingFlags mflags = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
                foreach (var fi in cur.GetFields(mflags))
                    if (!info.Fields.ContainsKey(fi.Name)) info.Fields[fi.Name] = fi;
                foreach (var pi in cur.GetProperties(mflags))
                    if (pi.CanWrite && pi.GetIndexParameters().Length == 0 && !info.Props.ContainsKey(pi.Name)) info.Props[pi.Name] = pi;
            }
            Cache[type] = info;
            return info;
        }

        internal static void SetNodeField(Node node, string name, Variant value)
        {
            if (node == null || string.IsNullOrEmpty(name)) return;
            var info = InfoFor(node.GetType());
            SetField(info, node, name, value, null);
        }

        internal static void SetNodeEntityField(Node node, string name, long birth, long lineage, GodotObject target)
        {
            if (node == null || string.IsNullOrEmpty(name)) return;
            var info = InfoFor(node.GetType());
            if (info.Fields.TryGetValue(name, out var fi))
            {
                if (fi.FieldType == typeof(Entity))
                    fi.SetValue(node, new Entity(unchecked((ulong)birth), unchecked((ulong)lineage)));
                else if (typeof(GodotObject).IsAssignableFrom(fi.FieldType))
                    fi.SetValue(node, Shows(target, fi.FieldType));
                return;
            }
            if (info.Props.TryGetValue(name, out var pi))
            {
                if (pi.PropertyType == typeof(Entity))
                    pi.SetValue(node, new Entity(unchecked((ulong)birth), unchecked((ulong)lineage)));
                else if (typeof(GodotObject).IsAssignableFrom(pi.PropertyType))
                    pi.SetValue(node, Shows(target, pi.PropertyType));
            }
        }

        // The entity each node's lines that follow its fields last ran for: they all run once it shows another
        sealed class KeptFor { public Entity Entity; }
        static readonly ConditionalWeakTable<Node, KeptFor> NodeKept = new ConditionalWeakTable<Node, KeptFor>();

        static object ShowKept(Node node)
        {
            if (!(node is ISimulatedNode shown) || !shown.Alive) return null;
            bool first = !NodeKept.TryGetValue(node, out var kept);
            if (first) NodeKept.Add(node, kept = new KeptFor());
            first |= kept.Entity != shown.Entity;
            kept.Entity = shown.Entity;
            try { ((IShownKept)node).PurrShow(first); }
            catch (Exception ex) { GD.PushError($"Purr: a line of {node.GetType().Name} that follows its fields failed: {ex}"); }
            return null;
        }

        internal static void DispatchNodeViews(Node node, bool first)
        {
            bool runsStatic = node is not SimulatedComponent || (Carrier(node) is Node up && FirstComponent(up) == node);
            DispatchViews(node, InfoFor(node.GetType()), first, runsStatic, null);
        }

        static void DispatchViews(Node node, NodeDispatchInfo info, bool first, bool runsStatic, Node[] comps)
        {
            TaskState[] waits = null;
            if (info.Waits && !NodeWaits.TryGetValue(node, out waits))
                NodeWaits.Add(node, waits = new TaskState[info.Views.Count]);
            for (int i = 0; i < info.Views.Count; i++)
            {
                if (waits != null && Waiting(waits[i])) continue;
                var result = info.Views[i](node);
                if (waits != null) waits[i] = Began(result, node);
            }
            // Keep the discovery order even when once-per-frame and per-entity views alternate.
            if (runsStatic)
                foreach (var view in info.StaticViews) view.Invoke(node, first, comps);
        }

        // The tasks of a node's [View]s that wait, in the order of its class's views: a view that waits isn't called
        // again until it is done
        static readonly ConditionalWeakTable<Node, TaskState[]> NodeWaits = new ConditionalWeakTable<Node, TaskState[]>();

        // Whether a view's task still waits for the node it was run for. One whose node shows another entity now is
        // abandoned, which ends its worker, and the view is run again.
        static bool Waiting(TaskState state)
        {
            if (state == null || !state.Waits) return false;
            if (state.Owned) return true;
            state.Abandon();
            return false;
        }

        // The task a view returned, where it waits, kept with the node it ran for and the entity that node shows
        static TaskState Began(object returned, Node node)
        {
            if (!(returned is PurrTask task) || task.state == null || !task.state.Waits) return null;
            task.state.owner = node;
            task.state.began = node is ISimulatedNode shown ? shown.Entity : default;
            return task.state;
        }

        // The plain node (no simulated script) whose entity a SimulatedComponent child is on, as the scene's bake makes
        // one for the components under it; null under a simulated node
        static Node Carrier(Node component) =>
            component.GetParent() is Node up && !(up is ISimulatedNode) ? up : null;

        static Node FirstComponent(Node parent)
        {
            for (int i = 0, count = parent.GetChildCount(); i < count; i++)
                if (parent.GetChild(i) is SimulatedComponent child) return child;
            return null;
        }

        internal static void DispatchNodeEvent(Node node, string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
        {
            var info = InfoFor(node.GetType());
            if (eventName.StartsWith("Changed<", StringComparison.Ordinal) && eventName.EndsWith(">", StringComparison.Ordinal))
            {
                string inner = eventName.Substring(8, eventName.Length - 9);
                int lastDot = inner.LastIndexOf('.');
                int prevDot = lastDot > 0 ? inner.LastIndexOf('.', lastDot - 1) : -1;
                string shortKey = prevDot >= 0 ? inner.Substring(prevDot + 1) : inner;
                if (info.LocalChangedHandlers.TryGetValue(shortKey, out var clist))
                {
                    for (int i = 0; i < clist.Count; i++)
                    {
                        var (method, fieldType, paramCount, wantVerified) = clist[i];
                        if (wantVerified && !verified) continue;
                        if (!wantVerified && !predicted) continue;
                        if (paramCount == 0)
                            method.Call(node, null, null);
                        else if (paramCount == 1)
                        {
                            object nv = fields != null && fields.TryGetValue("value", out var v) ? FromVariant(v, fieldType, Presentation.Shown) : null;
                            method.Call(node, nv, null);
                        }
                        else if (paramCount == 2)
                        {
                            object ov = fields != null && fields.TryGetValue("old", out var o) ? FromVariant(o, fieldType, Presentation.Shown) : null;
                            object nv = fields != null && fields.TryGetValue("value", out var v) ? FromVariant(v, fieldType, Presentation.Shown) : null;
                            method.Call(node, ov, nv);
                        }
                    }
                }
                return;
            }
            int dot = eventName.LastIndexOf('.');
            string shortName = dot >= 0 ? eventName.Substring(dot + 1) : eventName;
            var made = new MadeEvent(fields);
            InvokeLocal(node, info, shortName, eventName, ref made, predicted, verified);
            var subscribed = SubscribedTo(node, eventName, predicted, verified);
            if (subscribed == null) return;
            foreach (var (group, handler) in subscribed) InvokeHandler(handler, group, ref made);
        }

        // An event the runner has as a Dictionary (a contact, one sent to no node), as its handlers take it. Each takes a
        // copy of the one made here, and one that holds a collection or a node is made again for each: what a handler does
        // to a list is not what the next one hears.
        struct MadeEvent
        {
            readonly Godot.Collections.Dictionary fields;
            object made;
            Type type;

            public MadeEvent(Godot.Collections.Dictionary fields)
            {
                this.fields = fields;
                made = null;
                type = null;
            }

            public object As(Type eventType)
            {
                if (type == eventType) return made;
                object value = HydrateEvent(eventType, fields);
                if (StructInfoFor(eventType).Shared)
                {
                    type = eventType;
                    made = value;
                }
                return value;
            }
        }

        static void InvokeLocal(Node node, NodeDispatchInfo info, string shortName, string full, ref MadeEvent made, bool predicted, bool verified)
        {
            if (info.LocalHandlers.TryGetValue(shortName, out var list))
            {
                for (int i = 0; i < list.Count; i++)
                {
                    var (method, eventType, wantVerified, takesEvent) = list[i];
                    if (wantVerified && !verified) continue;
                    if (!wantVerified && !predicted) continue;
                    if (!IsEvent(eventType, full)) continue;
                    method.Call(node, takesEvent ? made.As(eventType) : null, null);
                }
            }
        }

        internal static void DispatchGlobalEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
        {
            // A static [ViewCall]'s made event, which names no entity (purr_runner.gd, _raise_step): its number and
            // the values the call sent, as the runner converted them
            if (eventName.StartsWith("PurrShown_", StringComparison.Ordinal) || eventName.StartsWith("PurrShownVerified_", StringComparison.Ordinal))
            {
                if (fields != null && fields.TryGetValue("line", out var line) && fields.TryGetValue("args", out var args))
                    DispatchViewCall(Convert.ToInt32(line.Obj), args.Obj as Godot.Collections.Array);
                return;
            }
            int dot = eventName.LastIndexOf('.');
            string shortName = dot >= 0 ? eventName.Substring(dot + 1) : eventName;
            var made = new MadeEvent(fields);
            if (ListenerGroups.TryGetValue(shortName, out var group) && Engine.GetMainLoop() is SceneTree tree)
            {
                foreach (var node in tree.GetNodesInGroup(group))
                    if (GodotObject.IsInstanceValid(node) && node is ISimulatedNode sim && sim.Alive)
                        InvokeLocal(node, InfoFor(node.GetType()), shortName, eventName, ref made, predicted, verified);
            }
            InvokeGlobalSubscriptions(eventName, ref made, predicted, verified);
        }

        static void InvokeGlobalSubscriptions(string full, ref MadeEvent made, bool predicted, bool verified)
        {
            var matches = Hearing(MatchSubs, full, predicted, verified);
            if (matches == null) return;
            foreach (var (group, handler) in matches) InvokeHandler(handler, group, ref made);
        }

        static void InvokeHandler(Delegate handler, Subscribed group, ref MadeEvent made)
        {
            if (handler is Action action)
                action();
            else
                group.Give(handler, made.As(group.EventType));
        }

        // Whether the node's class has the line and played it: the runner says a line nothing played (purr_runner.gd)
        internal static bool DispatchShownOnce(Node node, int line, Godot.Collections.Array args)
        {
            if (!(node is IShownOnce shown)) return false;
            var arr = new object[args?.Count ?? 0];
            for (int i = 0; i < arr.Length; i++)
                arr[i] = args[i].Obj;
            var values = new ShownValues(arr);
            return shown.PurrPlay(line, ref values);
        }

        // ---- Static [ViewCall]s ----

        // What plays a class's static [ViewCall]s: the `Purr__Called` the generator writes in a part of the class
        // (Generator.Shown.cs), false for a number the class hasn't
        delegate bool ViewCalls(int line, ref ShownValues values);

        // Every such class of the game's assemblies, found once, and each number by the class that played it
        static List<ViewCalls> viewCallClasses;
        static readonly Dictionary<int, ViewCalls> viewCallOf = new Dictionary<int, ViewCalls>();
        // The numbers no class plays, each said once
        static readonly HashSet<int> viewCallsUnplayed = new HashSet<int>();

        static List<ViewCalls> ViewCallClasses()
        {
            if (viewCallClasses != null) return viewCallClasses;
            var found = new List<ViewCalls>();
            var api = typeof(PurrGodotBridge).Assembly;
            string apiName = api.GetName().Name;
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
            {
                // The game's code: the assembly this is compiled into, and those built against it
                if (assembly != api && !Array.Exists(assembly.GetReferencedAssemblies(), r => r.Name == apiName)) continue;
                Type[] types;
                try { types = assembly.GetTypes(); }
                catch (ReflectionTypeLoadException e) { types = e.Types; }
                foreach (var type in types)
                {
                    if (type == null || type.ContainsGenericParameters) continue;
                    var plays = type.GetMethod("Purr__Called", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly,
                        null, new[] { typeof(int), typeof(ShownValues).MakeByRefType() }, null);
                    if (plays != null && plays.ReturnType == typeof(bool))
                        found.Add((ViewCalls)Delegate.CreateDelegate(typeof(ViewCalls), plays));
                }
            }
            return viewCallClasses = found;
        }

        internal static void DispatchViewCall(int line, Godot.Collections.Array args)
        {
            var arr = new object[args?.Count ?? 0];
            for (int i = 0; i < arr.Length; i++)
                arr[i] = args[i].Obj;
            var values = new ShownValues(arr);
            if (viewCallOf.TryGetValue(line, out var known))
            {
                known(line, ref values);
                return;
            }
            foreach (var plays in ViewCallClasses())
            {
                if (!plays(line, ref values)) continue;
                viewCallOf[line] = plays;
                return;
            }
            // The game was built from other scripts than the assembly Godot loaded
            if (viewCallsUnplayed.Add(line))
                GD.PushError($"Purr: the game sent the static [ViewCall] number {line}, which no class of the C# Godot loaded has. The C# scripts changed since the game or the C# solution was built. Build the solution (Build, at the editor's top right, or `dotnet build`), then run again.");
        }

        static object HydrateEvent(Type eventType, Godot.Collections.Dictionary fields)
            => HydrateStruct(eventType, fields, Presentation.Shown);

        sealed class StructInfo
        {
            public readonly (FieldInfo Field, string CamelName)[] Fields;
            public readonly (PropertyInfo Prop, string CamelName)[] Props;
            public readonly PropertyInfo[] InputProperties;
            public readonly bool Shared; // It holds values alone, so a copy of it is all its own

            static bool Values(Type type)
            {
                if (type.IsPrimitive || type.IsEnum || type == typeof(string)) return true;
                if (!type.IsValueType) return false;
                foreach (var field in type.GetFields(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance))
                    if (!Values(field.FieldType)) return false;
                return true;
            }

            public StructInfo(Type type)
            {
                Shared = Values(type);
                const BindingFlags flags = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
                var fs = type.GetFields(flags);
                var flist = new List<(FieldInfo, string)>(fs.Length);
                for (int i = 0; i < fs.Length; i++)
                {
                    var f = fs[i];
                    if (f.Name.Length > 0 && f.Name[0] == '<') continue;
                    string camel = f.Name.Length > 0 ? char.ToLowerInvariant(f.Name[0]) + f.Name.Substring(1) : f.Name;
                    flist.Add((f, camel));
                }
                Fields = flist.ToArray();

                var ps = type.GetProperties(flags);
                var plist = new List<(PropertyInfo, string)>();
                var inputs = new List<PropertyInfo>();
                for (int i = 0; i < ps.Length; i++)
                {
                    var p = ps[i];
                    // The lowerer stores auto-properties, including get-only ones. Never invoke a computed getter to send a value.
                    if (p.CanRead && type.GetField("<" + p.Name + ">k__BackingField", flags) != null)
                        inputs.Add(p);
                    if (!p.CanWrite || p.GetIndexParameters().Length != 0) continue;
                    string camel = p.Name.Length > 0 ? char.ToLowerInvariant(p.Name[0]) + p.Name.Substring(1) : p.Name;
                    plist.Add((p, camel));
                }
                Props = plist.ToArray();
                InputProperties = inputs.ToArray();
            }
        }

        static readonly Dictionary<Type, StructInfo> StructCache = new Dictionary<Type, StructInfo>();

        static StructInfo StructInfoFor(Type type)
        {
            if (StructCache.TryGetValue(type, out var info)) return info;
            info = new StructInfo(type);
            StructCache[type] = info;
            return info;
        }

        static object HydrateStruct(Type structType, Godot.Collections.Dictionary fields, Presentation presentation = null)
        {
            // (a class whose constructor takes something is made without it: every field is set from the match)
            var inst = structType.IsValueType || structType.GetConstructor(Type.EmptyTypes) != null
                ? Activator.CreateInstance(structType)
                : System.Runtime.CompilerServices.RuntimeHelpers.GetUninitializedObject(structType);
            if (fields == null) return inst;
            var sinfo = StructInfoFor(structType);
            for (int i = 0; i < sinfo.Fields.Length; i++)
            {
                var (f, camel) = sinfo.Fields[i];
                if (!fields.TryGetValue(f.Name, out var v) && !fields.TryGetValue(camel, out v))
                    continue;
                object val = FromVariant(v, f.FieldType, presentation);
                if (val == null ? !f.FieldType.IsValueType : f.FieldType.IsInstanceOfType(val))
                    f.SetValue(inst, val);
            }
            for (int i = 0; i < sinfo.Props.Length; i++)
            {
                var (p, camel) = sinfo.Props[i];
                if (!fields.TryGetValue(p.Name, out var v) && !fields.TryGetValue(camel, out v))
                    continue;
                object val = FromVariant(v, p.PropertyType, presentation);
                if (val == null ? !p.PropertyType.IsValueType : p.PropertyType.IsInstanceOfType(val))
                    p.SetValue(inst, val);
            }
            return inst;
        }

        sealed class StaticClassInfo
        {
            public readonly Dictionary<string, FieldInfo> Fields = new Dictionary<string, FieldInfo>(StringComparer.Ordinal);
            public readonly Dictionary<string, PropertyInfo> Props = new Dictionary<string, PropertyInfo>(StringComparer.Ordinal);
        }

        static Dictionary<string, StaticClassInfo> StaticsCache;

        static Dictionary<string, StaticClassInfo> EnsureStaticsCache()
        {
            if (StaticsCache != null) return StaticsCache;
            var map = new Dictionary<string, StaticClassInfo>(StringComparer.Ordinal);
            var assemblies = AppDomain.CurrentDomain.GetAssemblies();
            for (int a = 0; a < assemblies.Length; a++)
            {
                var asm = assemblies[a];
                if (asm.IsDynamic) continue;
                var aname = asm.GetName().Name;
                if (string.IsNullOrEmpty(aname)) continue;
                if (aname.StartsWith("System", StringComparison.Ordinal)
                    || aname.StartsWith("Microsoft", StringComparison.Ordinal)
                    || aname.Equals("netstandard", StringComparison.Ordinal)
                    || aname.Equals("mscorlib", StringComparison.Ordinal)
                    || aname.StartsWith("Godot", StringComparison.Ordinal)
                    || aname.Equals("PurrNet.Cheetah.Godot.Api", StringComparison.Ordinal))
                    continue;

                Type[] types;
                try
                {
                    types = asm.GetTypes();
                }
                catch (ReflectionTypeLoadException ex)
                {
                    types = ex.Types;
                }
                catch
                {
                    continue;
                }
                if (types == null) continue;

                const BindingFlags sflags = BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
                for (int ti = 0; ti < types.Length; ti++)
                {
                    var t = types[ti];
                    if (t == null || t.IsGenericTypeDefinition) continue;
                    var fields = t.GetFields(sflags);
                    var props = t.GetProperties(sflags);
                    StaticClassInfo sinfo = null;
                    for (int fi = 0; fi < fields.Length; fi++)
                    {
                        var f = fields[fi];
                        if (f.IsInitOnly || f.IsLiteral) continue;
                        if (f.Name.Length > 0 && f.Name[0] == '<') continue;
                        if (sinfo == null) sinfo = new StaticClassInfo();
                        sinfo.Fields[f.Name] = f;
                    }
                    for (int pi = 0; pi < props.Length; pi++)
                    {
                        var p = props[pi];
                        if (!p.CanWrite || p.GetIndexParameters().Length != 0) continue;
                        if (sinfo == null) sinfo = new StaticClassInfo();
                        sinfo.Props[p.Name] = p;
                    }
                    if (sinfo == null) continue;
                    string shortKey = t.Name + "Statics";
                    if (!map.ContainsKey(shortKey))
                        map[shortKey] = sinfo;
                    if (!string.IsNullOrEmpty(t.FullName))
                    {
                        string fullKey = t.FullName.Replace('+', '.') + "Statics";
                        map[fullKey] = sinfo;
                    }
                }
            }
            StaticsCache = map;
            return map;
        }

        internal static void SyncStatics(Godot.Collections.Dictionary singletons)
        {
            if (singletons == null || singletons.Count == 0) return;
            var cache = EnsureStaticsCache();
            foreach (var kv in singletons)
            {
                string tname = kv.Key.AsString();
                if (string.IsNullOrEmpty(tname)) continue;
                if (!cache.TryGetValue(tname, out var sinfo))
                {
                    int dot = tname.LastIndexOf('.');
                    if (dot < 0 || !cache.TryGetValue(tname.Substring(dot + 1), out sinfo))
                        continue;
                }
                if (!(kv.Value.Obj is Godot.Collections.Dictionary fields)) continue;
                foreach (var fkv in fields)
                {
                    string fname = fkv.Key.AsString();
                    if (string.IsNullOrEmpty(fname)) continue;
                    if (sinfo.Fields.TryGetValue(fname, out var fi))
                    {
                        if (typeof(Resource).IsAssignableFrom(fi.FieldType)) continue;
                        object converted = FromVariant(fkv.Value, fi.FieldType, Presentation.Shown);
                        if (converted == null ? !fi.FieldType.IsValueType : fi.FieldType.IsInstanceOfType(converted))
                            fi.SetValue(null, converted);
                    }
                    else if (sinfo.Props.TryGetValue(fname, out var pi))
                    {
                        if (typeof(Resource).IsAssignableFrom(pi.PropertyType)) continue;
                        object converted = FromVariant(fkv.Value, pi.PropertyType, Presentation.Shown);
                        if (converted == null ? !pi.PropertyType.IsValueType : pi.PropertyType.IsInstanceOfType(converted))
                            pi.SetValue(null, converted);
                    }
                }
            }
        }

        internal static object FromVariant(Variant v, Type target, Presentation presentation = null)
        {
            // A `T?`: nothing, the value, or as the game keeps one (a worker's result): its value and whether it's there
            var maybe = Nullable.GetUnderlyingType(target);
            if (maybe != null)
            {
                if (v.Obj == null) return null;
                if (v.Obj is Godot.Collections.Dictionary kept && kept.Count == 2 && kept.TryGetValue("ok", out var there) && kept.TryGetValue("value", out var held))
                    return there.AsBool() ? FromVariant(held, maybe, presentation) : null;
                return FromVariant(v, maybe, presentation);
            }
            if (target == typeof(byte)) return unchecked((byte)v.AsInt32());
            if (target == typeof(sbyte)) return unchecked((sbyte)v.AsInt32());
            if (target == typeof(short)) return unchecked((short)v.AsInt32());
            if (target == typeof(ushort)) return unchecked((ushort)v.AsInt32());
            if (target == typeof(int)) return v.AsInt32();
            if (target == typeof(uint)) return unchecked((uint)v.AsInt64());
            if (target == typeof(long)) return v.AsInt64();
            if (target == typeof(ulong)) return unchecked((ulong)v.AsInt64());
            if (target == typeof(float)) return v.AsSingle();
            if (target == typeof(double)) return v.Obj is double dv ? dv : (double)v.AsSingle();
            if (target == typeof(bool)) return v.AsBool();
            if (target == typeof(string)) return v.AsString();
            if (target == typeof(char)) return ShownValues.Letter(v.AsInt64());
            if (target == typeof(Transform3D)) return v.VariantType == Variant.Type.Projection ? new Transform3D(v.As<Projection>()) : v.As<Transform3D>();
            if (target == typeof(Vector2)) return v.AsVector2();
            if (target == typeof(Vector3)) return v.AsVector3();
            if (target == typeof(Vector4)) return v.As<Vector4>();
            if (target == typeof(Vector2I)) return v.As<Vector2I>();
            if (target == typeof(Vector3I)) return v.As<Vector3I>();
            if (target == typeof(Quaternion)) return v.As<Quaternion>();
            if (target == typeof(Color)) return v.As<Color>();
            if (target == typeof(PlayerID)) return new PlayerID(unchecked((ulong)v.AsInt64()));
            if (target == typeof(Entity))
            {
                if (v.Obj is Entity ent) return ent;
                if (v.Obj is ISimulatedNode sn) return sn.Entity;
                if (v.Obj is Godot.Collections.Dictionary ed)
                {
                    long birth = ed.TryGetValue("birth", out var bv) ? bv.AsInt64() : 0L;
                    long lineage = ed.TryGetValue("lineage", out var lv) ? lv.AsInt64() : 0L;
                    return new Entity(unchecked((ulong)birth), unchecked((ulong)lineage));
                }
                return default(Entity);
            }
            if (target == typeof(LocalEntity))
            {
                if (v.Obj is LocalEntity lent) return lent;
                if (v.Obj is Godot.Collections.Dictionary ed)
                {
                    long birth = ed.TryGetValue("birth", out var bv) ? bv.AsInt64() : 0L;
                    long lineage = ed.TryGetValue("lineage", out var lv) ? lv.AsInt64() : 0L;
                    return new LocalEntity(unchecked((ulong)birth), unchecked((ulong)lineage));
                }
                return default(LocalEntity);
            }
            if (target.IsEnum) return Enum.ToObject(target, v.AsInt32());
            if (Unmade(target)) return null;
            if (v.VariantType >= Variant.Type.PackedByteArray && v.VariantType < Variant.Type.Max) return FromPacked((Array)v.Obj, target, presentation);
            if (target.IsArray && v.Obj is Godot.Collections.Array srcArr)
            {
                var elemType = target.GetElementType();
                var arr = Array.CreateInstance(elemType, srcArr.Count);
                for (int i = 0; i < srcArr.Count; i++)
                    arr.SetValue(FromVariant(srcArr[i], elemType, presentation), i);
                return arr;
            }
            if (target.IsGenericType)
            {
                var gen = target.GetGenericTypeDefinition();
                if (gen == typeof(List<>) && v.Obj is Godot.Collections.Array srcList)
                {
                    var elemType = target.GetGenericArguments()[0];
                    var list = (System.Collections.IList)Activator.CreateInstance(target);
                    for (int i = 0; i < srcList.Count; i++)
                        list.Add(FromVariant(srcList[i], elemType, presentation));
                    return list;
                }
                if (gen == typeof(HashSet<>) && v.Obj is Godot.Collections.Array srcSet)
                {
                    var elemType = target.GetGenericArguments()[0];
                    var set = Activator.CreateInstance(target);
                    var add = target.GetMethod("Add");
                    for (int i = 0; i < srcSet.Count; i++)
                        add?.Invoke(set, new[] { FromVariant(srcSet[i], elemType, presentation) });
                    return set;
                }
                if (gen == typeof(Dictionary<,>) && v.Obj is Godot.Collections.Dictionary srcDict)
                {
                    var args = target.GetGenericArguments();
                    var dict = (System.Collections.IDictionary)Activator.CreateInstance(target);
                    foreach (var kv in srcDict)
                        dict[FromVariant(kv.Key, args[0], presentation)] = FromVariant(kv.Value, args[1], presentation);
                    return dict;
                }
            }
            if (typeof(GodotObject).IsAssignableFrom(target))
            {
                object raw = v.Obj;
                GodotObject obj = raw as GodotObject;
                if (presentation != null && raw is Godot.Collections.Dictionary ed && ed.Count == 2 &&
                    ed.TryGetValue("birth", out var b) && ed.TryGetValue("lineage", out var l))
                    obj = Shows(presentation.Resolve(unchecked((ulong)b.AsInt64()), unchecked((ulong)l.AsInt64())), target);
                return target.IsInstanceOfType(obj) ? obj : null;
            }
            if (target.IsValueType && !target.IsPrimitive && !target.IsEnum)
            {
                if (v.Obj != null && target.IsInstanceOfType(v.Obj)) return v.Obj;
                if (v.Obj is Godot.Collections.Dictionary srcStruct)
                    return HydrateStruct(target, srcStruct, presentation);
                return Activator.CreateInstance(target);
            }
            // A plain class of the game's, which comes field by field as a struct does
            if (v.Obj is Godot.Collections.Dictionary srcObject && !target.IsInstanceOfType(v.Obj))
                return HydrateStruct(target, srcObject, presentation);
            return target.IsInstanceOfType(v.Obj) ? v.Obj : null;
        }

        // A field's or a worker's list of numbers, vectors or colors, which comes whole: the array itself, or a List of it.
        // One of bools comes as bytes, and one of an enum as ints or, for `enum Grip : byte`, bytes
        static object FromPacked(Array packed, Type target, Presentation presentation)
        {
            var element = target.IsArray ? target.GetElementType() : target.IsGenericType ? target.GetGenericArguments()[0] : null;
            if (element != null && ((packed is byte[] && element == typeof(bool)) || (packed is byte[] or int[] && element.IsEnum)))
            {
                var made = Array.CreateInstance(element, packed.Length);
                if (element == typeof(bool) || Enum.GetUnderlyingType(element) == packed.GetType().GetElementType())
                    Buffer.BlockCopy(packed, 0, made, 0, Buffer.ByteLength(packed));
                else
                    for (int i = 0; i < packed.Length; i++) made.SetValue(Enum.ToObject(element, packed.GetValue(i)), i);
                packed = made;
            }
            if (target == packed.GetType()) return packed;
            if (target == typeof(List<>).MakeGenericType(packed.GetType().GetElementType())) return Activator.CreateInstance(target, packed);
            // Any other (`uint[]`, a HashSet<int>, Godot's own Array) takes them one at a time
            var each = new Godot.Collections.Array();
            foreach (object value in packed) each.Add(ToVariant(value));
            return FromVariant(each, target, presentation);
        }

        internal static Variant ToVariant(object v)
        {
            if (v == null) return default;
            if (v is byte by) return (int)by;
            if (v is sbyte sby) return (int)sby;
            if (v is short sh) return (int)sh;
            if (v is ushort ush) return (int)ush;
            if (v is int i) return i;
            if (v is uint ui) return (long)ui;
            if (v is long l) return l;
            if (v is ulong ul) return unchecked((long)ul);
            if (v is float f) return f;
            if (v is double d) return d;
            if (v is bool b) return b;
            if (v is string s) return s;
            if (v is Vector2 v2) return v2;
            if (v is Vector3 v3) return v3;
            if (v is Vector4 v4) return v4;
            if (v is Vector2I v2i) return v2i;
            if (v is Vector3I v3i) return v3i;
            if (v is Quaternion q) return q;
            if (v is Color c) return c;
            if (v is char ch) return (int)ch;
            if (v is Rect2 r) return r;
            if (v is Basis basis) return basis;
            if (v is Transform3D t) return new Projection(t);   // How the match keeps one
            if (v is Enum) return Convert.ToInt32(v);
            if (v is PlayerID p) return unchecked((long)p.Id);
            if (v is TrackedTransform tracked) return new Godot.Collections.Dictionary { ["position"] = tracked.Position, ["rotation"] = tracked.Rotation };
            if (v is Entity e)
            {
                var ed = new Godot.Collections.Dictionary();
                ed["birth"] = unchecked((long)e.birth);
                ed["lineage"] = unchecked((long)e.lineage);
                return ed;
            }
            if (v is ISimulatedNode sn)
            {
                var ed = new Godot.Collections.Dictionary();
                ed["birth"] = unchecked((long)sn.Entity.birth);
                ed["lineage"] = unchecked((long)sn.Entity.lineage);
                return ed;
            }
            if (v is GodotObject o) return o;
            return CompositeVariant(v);
        }
    }
}
