// The events a frame's C# nodes hear, read where they lie. The extension packs a run of them whole
// (godot/extension/purr_godot.c, pack_event) and the runner hands it on (_PurrHear): no Dictionary an event, no boxed
// event and no reflection a call.
using System;
using System.Collections.Generic;
using System.Linq.Expressions;
using System.Reflection;
using System.Runtime.CompilerServices;
using Godot;
using Expression = System.Linq.Expressions.Expression;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        const int HeardPredicted = 1, HeardVerified = 2;

        // A method is called through reflection until it has heard this many: compiling a call costs a frame about what
        // a hundred such calls do, and most events of a game are rare.
        const int CompileAfter = 32;

        // The event being raised: its bytes among the batch's words, and the values its bytes can't hold (text, lists)
        sealed class HeardEvent
        {
            public int[] Words = Array.Empty<int>();
            public Godot.Collections.Array Values;
            public int At, First;

            public int Int(int offset) => Words[At + (offset >> 2)];
            public byte Byte(int offset) => (byte)(Words[At + (offset >> 2)] >> ((offset & 3) << 3));
            public bool Bool(int offset) => Byte(offset) != 0;
            public float Float(int offset) => BitConverter.Int32BitsToSingle(Int(offset));
            public long Long(int offset) => (long)((ulong)(uint)Int(offset) | (ulong)(uint)Int(offset + 4) << 32);
            public double Double(int offset) => BitConverter.Int64BitsToDouble(Long(offset));
            public Vector2 Vector2(int offset) => new Vector2(Float(offset), Float(offset + 4));
            public Vector3 Vector3(int offset) => new Vector3(Float(offset), Float(offset + 4), Float(offset + 8));
            public Vector4 Vector4(int offset) => new Vector4(Float(offset), Float(offset + 4), Float(offset + 8), Float(offset + 12));
            public Vector2I Vector2I(int offset) => new Vector2I(Int(offset), Int(offset + 4));
            public Vector3I Vector3I(int offset) => new Vector3I(Int(offset), Int(offset + 4), Int(offset + 8));
            public Quaternion Quaternion(int offset) => new Quaternion(Float(offset), Float(offset + 4), Float(offset + 8), Float(offset + 12));
            public Color Color(int offset) => new Color(Float(offset), Float(offset + 4), Float(offset + 8), Float(offset + 12));
            public Entity Entity(int offset) => new Entity((ulong)Long(offset), (ulong)Long(offset + 8));
            public PlayerID Player(int offset) => new PlayerID((uint)Int(offset));

            // A field as the runner's Dictionary would have it, for a member of another type than its bytes'
            public Variant Value(in EventField field)
            {
                switch (field.Code)
                {
                    case 1: return Int(field.At);
                    case 2: return Float(field.At);
                    case 3: return Long(field.At);
                    case 4: return Double(field.At);
                    case 5: return (int)Byte(field.At);
                    case 6: return Bool(field.At);
                    case 7: return Vector2(field.At);
                    case 8: return Vector3(field.At);
                    case 9: return Vector4(field.At);
                    case 10: return Vector2I(field.At);
                    case 11: return Vector3I(field.At);
                    case 13: return Quaternion(field.At);
                    case 14: return Color(field.At);
                    case 15: return ToVariant(Entity(field.At));
                    case 16: return (long)(uint)Int(field.At);
                    default: return Values[First + field.At];
                }
            }

            // ...and the member's own value where the field has none of its type
            public T Convert<T>(EventField field, T was)
            {
                using var value = Value(field);
                object made = FromVariant(value, typeof(T), Presentation.Shown);
                return made == null ? (typeof(T).IsValueType ? was : default) : made is T fits ? fits : was;
            }
        }

        // Where an event's field is: its bytes' offset, or for Code 0 its place among the event's values
        readonly struct EventField
        {
            public readonly int Code, At;
            public EventField(int code, int at) { Code = code; At = at; }

            // What reads it for a member of `type` with no conversion, null for a member of another type
            public string Reader(Type type)
            {
                switch (Code)
                {
                    case 1: return type == typeof(int) || type.IsEnum ? nameof(HeardEvent.Int) : null;
                    case 2: return type == typeof(float) ? nameof(HeardEvent.Float) : null;
                    case 3: return type == typeof(long) ? nameof(HeardEvent.Long) : null;
                    case 4: return type == typeof(double) ? nameof(HeardEvent.Double) : null;
                    case 5: return type == typeof(byte) ? nameof(HeardEvent.Byte) : null;
                    case 6: return type == typeof(bool) ? nameof(HeardEvent.Bool) : null;
                    case 7: return type == typeof(Vector2) ? nameof(HeardEvent.Vector2) : null;
                    case 8: return type == typeof(Vector3) ? nameof(HeardEvent.Vector3) : null;
                    case 9: return type == typeof(Vector4) ? nameof(HeardEvent.Vector4) : null;
                    case 10: return type == typeof(Vector2I) ? nameof(HeardEvent.Vector2I) : null;
                    case 11: return type == typeof(Vector3I) ? nameof(HeardEvent.Vector3I) : null;
                    case 13: return type == typeof(Quaternion) ? nameof(HeardEvent.Quaternion) : null;
                    case 14: return type == typeof(Color) ? nameof(HeardEvent.Color) : null;
                    case 15: return type == typeof(Entity) ? nameof(HeardEvent.Entity) : null;
                    case 16: return type == typeof(PlayerID) ? nameof(HeardEvent.Player) : null;
                    default: return null;
                }
            }
        }

        // One of the game's events as this build of it lays it out, and who hears it
        sealed class EventTable
        {
            public string Name;     // The struct's, or `Unit.health` for the change of a field of Unit's
            public string Full;     // The event's in the match: Name, or `Duel.Hit` for one of a namespace's
            public bool Changed;
            public readonly Dictionary<string, EventField> Fields = new Dictionary<string, EventField>(StringComparer.Ordinal);
            readonly Dictionary<NodeDispatchInfo, Hearer[]> hearers = new Dictionary<NodeDispatchInfo, Hearer[]>();
            readonly Dictionary<Type, object> readers = new Dictionary<Type, object>();
            NodeDispatchInfo lastInfo;
            Hearer[] last;

            public Hearer[] HearersOf(NodeDispatchInfo info)
            {
                if (ReferenceEquals(info, lastInfo)) return last;
                if (!hearers.TryGetValue(info, out var found))
                {
                    found = Array.Empty<Hearer>();
                    if (Changed)
                    {
                        if (info.LocalChangedHandlers.TryGetValue(Name, out var changed)) found = changed.FindAll(h => h.ParamCount <= 2).ConvertAll(h => new Hearer(this, h)).ToArray();
                    }
                    else if (info.LocalHandlers.TryGetValue(Name, out var list)) found = list.FindAll(h => IsEvent(h.EventType, Full)).ConvertAll(h => new Hearer(this, h)).ToArray();
                    hearers[info] = found;
                }
                lastInfo = info;
                return last = found;
            }

            public EventReader<T> ReaderOf<T>()
            {
                if (!readers.TryGetValue(typeof(T), out var reader)) readers[typeof(T)] = reader = new EventReader<T>(this);
                return (EventReader<T>)reader;
            }

            bool Find(string name, string camel, out EventField field) => Fields.TryGetValue(name, out field) || Fields.TryGetValue(camel, out field);

            public object Read(Type type, HeardEvent heard)
            {
                var made = Activator.CreateInstance(type);
                var info = StructInfoFor(type);
                foreach (var (member, camel) in info.Fields)
                    if (Find(member.Name, camel, out var field) && Fits(field, member.FieldType, heard, out var value)) member.SetValue(made, value);
                foreach (var (member, camel) in info.Props)
                    if (Find(member.Name, camel, out var field) && Fits(field, member.PropertyType, heard, out var value)) member.SetValue(made, value);
                return made;
            }

            static bool Fits(in EventField field, Type type, HeardEvent heard, out object made)
            {
                using var value = heard.Value(field);
                made = FromVariant(value, type, Presentation.Shown);
                return made == null ? !type.IsValueType : type.IsInstanceOfType(made);
            }

            // The same, compiled: `into` made and its members written. Null where the type can't be (a readonly field).
            public Expression Compiled(ParameterExpression into, ParameterExpression heard)
            {
                var type = into.Type;
                var lines = new List<Expression> { Expression.Assign(into, Expression.New(type)) };
                var info = StructInfoFor(type);
                foreach (var (member, camel) in info.Fields)
                {
                    if (!Find(member.Name, camel, out var field)) continue;
                    if (member.IsInitOnly) return null;
                    lines.Add(Line(Expression.Field(into, member), field, heard));
                }
                foreach (var (member, camel) in info.Props)
                    if (Find(member.Name, camel, out var field)) lines.Add(Line(Expression.Property(into, member), field, heard));
                return Expression.Block(lines);
            }

            static Expression Line(MemberExpression member, in EventField field, ParameterExpression heard) =>
                Expression.Assign(member, Reading(field, member.Type, member, heard));

            static Expression Reading(in EventField field, Type type, Expression was, ParameterExpression heard)
            {
                string reader = field.Reader(type);
                Expression value = reader != null
                    ? Expression.Call(heard, reader, null, Expression.Constant(field.At))
                    : Expression.Call(heard, nameof(HeardEvent.Convert), new[] { type }, Expression.Constant(field), was);
                return value.Type != type ? Expression.Convert(value, type) : value;   // an enum
            }

            // A changed field's value, `old` or the new `value`, as its handler takes it
            public object ReadChanged(string which, Type type, HeardEvent heard)
            {
                if (!Fields.TryGetValue(which, out var field)) return null;
                using var value = heard.Value(field);
                return FromVariant(value, type, Presentation.Shown);
            }

            public Expression CompiledChanged(string which, Type type, ParameterExpression heard) =>
                Fields.TryGetValue(which, out var field) ? Reading(field, type, Expression.Default(type), heard) : Expression.Default(type);
        }

        // An event read as T, for the handlers code subscribed
        sealed class EventReader<T>
        {
            readonly EventTable table;
            Func<HeardEvent, T> compiled;
            int reads;

            public EventReader(EventTable table) => this.table = table;

            public T Read(HeardEvent heard)
            {
                if (compiled != null) return compiled(heard);
                if (RuntimeFeature.IsDynamicCodeSupported && ++reads == CompileAfter)
                {
                    var made = Expression.Variable(typeof(T));
                    var from = Expression.Parameter(typeof(HeardEvent));
                    var read = table.Compiled(made, from);
                    if (read != null)
                    {
                        compiled = Expression.Lambda<Func<HeardEvent, T>>(Expression.Block(new[] { made }, read, made), from).Compile();
                        return compiled(heard);
                    }
                }
                return (T)table.Read(typeof(T), heard);
            }
        }

        // One [On<T>, Local] or [OnChanged(...), Local] method of a class
        sealed class Hearer
        {
            public readonly bool Verified;
            readonly EventTable table;
            readonly MethodInfo method;
            readonly Type type;        // The event it takes, null for a method with no parameter
            readonly string[] values;  // ...or for a field's change, which of its values it takes: `type` is the field's
            Action<Node, HeardEvent> compiled;
            int calls;

            public Hearer(EventTable table, (LocalMethod Method, Type EventType, bool Verified, bool TakesEvent) handler)
            {
                this.table = table;
                method = handler.Method.Method;
                type = handler.TakesEvent ? handler.EventType : null;
                Verified = handler.Verified;
            }

            public Hearer(EventTable table, (LocalMethod Method, Type FieldType, int ParamCount, bool Verified) handler)
            {
                this.table = table;
                method = handler.Method.Method;
                type = handler.FieldType;
                values = handler.ParamCount == 0 ? Array.Empty<string>() : handler.ParamCount == 1 ? new[] { "value" } : new[] { "old", "value" };
                Verified = handler.Verified;
            }

            object[] Given(HeardEvent heard) => values != null
                ? Array.ConvertAll(values, which => table.ReadChanged(which, type, heard))
                : type == null ? null : new[] { table.Read(type, heard) };

            public void Call(Node node, HeardEvent heard)
            {
                if (compiled == null && RuntimeFeature.IsDynamicCodeSupported && ++calls == CompileAfter) compiled = Compile();
                if (compiled != null) compiled(node, heard);
                else method.Invoke(node, Given(heard));
            }

            Action<Node, HeardEvent> Compile()
            {
                if (method.ContainsGenericParameters) return null;
                var node = Expression.Parameter(typeof(Node));
                var heard = Expression.Parameter(typeof(HeardEvent));
                var on = Expression.Convert(node, method.DeclaringType);
                if (values != null)
                {
                    foreach (var taken in method.GetParameters())
                        if (taken.ParameterType != type) return null;
                    return Expression.Lambda<Action<Node, HeardEvent>>(
                        Expression.Call(on, method, Array.ConvertAll(values, which => table.CompiledChanged(which, type, heard))), node, heard).Compile();
                }
                if (type == null) return Expression.Lambda<Action<Node, HeardEvent>>(Expression.Call(on, method), node, heard).Compile();
                var made = Expression.Variable(type);
                var read = table.Compiled(made, heard);
                if (read == null) return null;
                var parameter = method.GetParameters()[0].ParameterType;
                if (parameter != type) return null;   // `in`
                return Expression.Lambda<Action<Node, HeardEvent>>(
                    Expression.Block(new[] { made }, read, Expression.Call(on, method, made)), node, heard).Compile();
            }
        }

        // What code subscribed on a node, in the order each (event, verified) was first asked for. It goes with its node.
        sealed class Subscribed
        {
            public Type EventType;
            public bool Verified;
            public readonly List<Delegate> Handlers = new List<Delegate>();
            // Made where the event's type is known, as it is asked for: a player compiled ahead can't make them later
            public Action<Delegate, EventTable, HeardEvent> Raise;
            public Action<Delegate, object> Give;   // ...an event that is made already (MadeEvent)
        }

        // A .purr file's event has a struct in a namespace of its own, by its whole name in the match: `Duel.Hit` is
        // PurrNet.Cheetah.Game.Duel.Hit. C#'s own go by their struct's name alone
        const string SharedSpace = "PurrNet.Cheetah.Game.";
        static readonly Dictionary<(Type, string), bool> Same = new Dictionary<(Type, string), bool>();

        static bool IsShared(Type type) => (type.Namespace + ".").StartsWith(SharedSpace, StringComparison.Ordinal);

        // Whether the match's event `full` is `type`
        static bool IsEvent(Type type, string full)
        {
            if (Same.TryGetValue((type, full), out bool same)) return same;
            same = IsShared(type) ? string.Equals(type.FullName.Substring(SharedSpace.Length), full, StringComparison.Ordinal)
                : string.Equals(type.Name, full.Substring(full.LastIndexOf('.') + 1), StringComparison.Ordinal) && type.Assembly.GetType(SharedSpace + full) == null;
            return Same[(type, full)] = same;
        }

        static readonly ConditionalWeakTable<Node, List<Subscribed>> EntitySubs = new ConditionalWeakTable<Node, List<Subscribed>>();
        static bool anySubscribed;

        static void RaiseSubscribed<T>(Delegate handler, EventTable table, HeardEvent heard) where T : struct, IEvent
        {
            if (handler is Action plain) plain();
            else if (handler is Action<T> typed) typed(table.ReaderOf<T>().Read(heard));
            else handler.DynamicInvoke(table.Read(typeof(T), heard));
        }

        static void GiveSubscribed<T>(Delegate handler, object made) => ((Action<T>)handler)((T)made);

        // ...and on the match itself, for each event sent in it, to a node or to none
        static readonly List<Subscribed> MatchSubs = new List<Subscribed>();

        internal static void SubscribeGlobal<T>(Delegate handler, bool verified) where T : struct, IEvent
        {
            if (handler != null) Subscribe<T>(MatchSubs, handler, verified);
        }

        // One that the runner has as a Dictionary, sent to a node: the match's hear it too (Presentation.Hear, of a packed one)
        internal static void DispatchMatchEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
        {
            var made = new MadeEvent(fields);
            InvokeGlobalSubscriptions(eventName, ref made, predicted, verified);
        }

        internal static void UnsubscribeGlobal<T>(Delegate handler, bool verified) where T : struct, IEvent =>
            MatchSubs.Find(s => s.EventType == typeof(T) && s.Verified == verified)?.Handlers.Remove(handler);

        internal static void SubscribeEntity<T>(Node node, Delegate handler, bool verified) where T : struct, IEvent
        {
            if (node == null || handler == null) return;
            anySubscribed = true;
            Subscribe<T>(EntitySubs.GetValue(node, static _ => new List<Subscribed>()), handler, verified);
        }

        // Something here waits for the server to confirm what it hears, which the runner tells the match (purr_runner.gd)
        static void Waits() => Engine.GetMainLoop()?.SetMeta(WaitsMeta, true);

        static readonly StringName WaitsMeta = "_purr_waits";

        static void Subscribe<T>(List<Subscribed> of, Delegate handler, bool verified) where T : struct, IEvent
        {
            var group = of.Find(s => s.EventType == typeof(T) && s.Verified == verified);
            if (group == null) of.Add(group = new Subscribed { EventType = typeof(T), Verified = verified, Raise = RaiseSubscribed<T>, Give = GiveSubscribed<T> });
            group.Handlers.Add(handler);
            if (verified) Waits();
            Runner()?.Call("want_event", IsShared(typeof(T)) ? typeof(T).FullName.Substring(SharedSpace.Length) : typeof(T).FullName ?? typeof(T).Name, ReferenceEquals(of, MatchSubs));
        }

        internal static void UnsubscribeEntity<T>(Node node, Delegate handler, bool verified) where T : struct, IEvent
        {
            if (node != null && EntitySubs.TryGetValue(node, out var of))
                of.Find(s => s.EventType == typeof(T) && s.Verified == verified)?.Handlers.Remove(handler);
        }

        static List<(Subscribed Group, Delegate Handler)> SubscribedTo(Node node, string full, bool predicted, bool verified) =>
            anySubscribed && EntitySubs.TryGetValue(node, out var of) ? Hearing(of, full, predicted, verified) : null;

        // Those that hear the event, copied: a handler can subscribe and unsubscribe
        static List<(Subscribed Group, Delegate Handler)> Hearing(List<Subscribed> of, string full, bool predicted, bool verified)
        {
            List<(Subscribed, Delegate)> matches = null;
            foreach (var group in of)
            {
                if (!(group.Verified ? verified : predicted) || !full.EndsWith(group.EventType.Name, StringComparison.Ordinal) || !IsEvent(group.EventType, full)) continue;
                foreach (var handler in group.Handlers) (matches ??= new List<(Subscribed, Delegate)>()).Add((group, handler));
            }
            return matches;
        }

        internal sealed partial class Presentation
        {
            readonly Dictionary<int, EventTable> events = new Dictionary<int, EventTable>();
            HeardEvent spare = new HeardEvent();

            // A frame's run of events: words of (type, slot, flags, its bytes' words, its first value), then its bytes; and
            // before the first of a type, (-1 - type, fields, its name) and each field's (code, offset, name)
            internal void Hear(Godot.Collections.Array batch)
            {
                if (batch == null || batch.Count == 0) return;
                var heard = spare ?? new HeardEvent();
                spare = null;
                heard.Values = batch;
                try
                {
                    int count = TakeWords(batch, ref heard.Words);
                    for (int i = 0; i < count;)
                    {
                        if (heard.Words[i] < 0)
                        {
                            i = Learn(heard, i);
                            continue;
                        }
                        int slot = heard.Words[i + 1], flags = heard.Words[i + 2];
                        heard.First = heard.Words[i + 4];
                        heard.At = i + 5;
                        bool known = events.TryGetValue(heard.Words[i], out var table);
                        i += 5 + heard.Words[i + 3];
                        if (!known) continue;
                        if (slot < 0) RaiseEverywhere(table, heard, flags);
                        else if (slot < Slots.Length)
                        {
                            var entry = Slots[slot];
                            if (entry.NodeInfo != null) Raise(entry.Node, entry.NodeInfo, table, heard, flags);
                            foreach (var comp in entry.Comps ?? Array.Empty<Node>())
                                if (comp is ISimulatedNode) Raise(comp, InfoFor(comp.GetType()), table, heard, flags);
                        }
                        if (MatchSubs.Count > 0 && !table.Changed) RaiseMatch(table, heard, flags);
                    }
                }
                finally
                {
                    heard.Values = null;
                    spare = heard;
                }
            }

            int Learn(HeardEvent heard, int i)
            {
                using var name = heard.Values[heard.Words[i + 2]];
                string full = name.AsString();
                var table = new EventTable { Changed = full.StartsWith("Changed<", StringComparison.Ordinal) };
                if (table.Changed) full = full.Substring(8, full.Length - 9);
                int dot = full.LastIndexOf('.');
                if (table.Changed && dot > 0) dot = full.LastIndexOf('.', dot - 1);
                table.Name = full.Substring(dot + 1);
                table.Full = full;
                int fields = heard.Words[i + 1], values = 0;
                events[-1 - heard.Words[i]] = table;
                i += 3;
                for (int f = 0; f < fields; f++, i += 3)
                {
                    using var field = heard.Values[heard.Words[i + 2]];
                    int code = heard.Words[i];
                    table.Fields[field.AsString()] = new EventField(code, code == 0 ? values++ : heard.Words[i + 1]);
                }
                return i;
            }

            // An event sent to no node: each node of a class that hears it, in the tree's order
            static void RaiseEverywhere(EventTable table, HeardEvent heard, int flags)
            {
                if (ListenerGroups.TryGetValue(table.Name, out var group) && Engine.GetMainLoop() is SceneTree tree)
                    foreach (var node in tree.GetNodesInGroup(group))
                        if (GodotObject.IsInstanceValid(node) && node is ISimulatedNode shown && shown.Alive)
                            Raise(node, InfoFor(node.GetType()), table, heard, flags, false);
            }

            static void RaiseMatch(EventTable table, HeardEvent heard, int flags)
            {
                var subscribed = Hearing(MatchSubs, table.Full, (flags & HeardPredicted) != 0, (flags & HeardVerified) != 0);
                if (subscribed == null) return;
                foreach (var (of, handler) in subscribed)
                {
                    try { of.Raise(handler, table, heard); }
                    catch (Exception ex) { Failed(table, "PurrEvents.Subscribe", ex); }
                }
            }

            static void Failed(EventTable table, string where, Exception ex) =>
                GD.PushError($"Purr: a handler of {table.Name} on {where} failed: {(ex as TargetInvocationException)?.InnerException ?? ex}");

            // `own`: it was sent to this node, so what code subscribed on it hears it too
            static void Raise(Node node, NodeDispatchInfo info, EventTable table, HeardEvent heard, int flags, bool own = true)
            {
                bool predicted = (flags & HeardPredicted) != 0, verified = (flags & HeardVerified) != 0;
                if (!GodotObject.IsInstanceValid(node)) return;
                try
                {
                    foreach (var hearer in table.HearersOf(info))
                        if (hearer.Verified ? verified : predicted) hearer.Call(node, heard);
                    var subscribed = own ? SubscribedTo(node, table.Full, predicted, verified) : null;
                    if (subscribed == null) return;
                    foreach (var (group, handler) in subscribed) group.Raise(handler, table, heard);
                }
                catch (Exception ex)
                {
                    Failed(table, node.GetType().Name, ex);
                }
            }

            // The batch's first value, copied to an array that is kept: a handler can call back into Godot
            static int TakeWords(Godot.Collections.Array batch, ref int[] words)
            {
#if NET8_0_OR_GREATER
                using var owner = Godot.NativeInterop.VariantUtils.CreateFromArray(batch);
                unsafe
                {
                    ref readonly var first = ref owner.Array.Elements[0];
                    if (first.Type != Variant.Type.PackedInt32Array) return 0;
                    using var packed = Godot.NativeInterop.NativeFuncs.godotsharp_variant_as_packed_int32_array(in first);
                    if (words.Length < packed.Size) words = new int[Math.Max(packed.Size, 2 * words.Length)];
                    new ReadOnlySpan<int>(packed.Buffer, packed.Size).CopyTo(words);
                    return packed.Size;
                }
#else
                // The compiler's Godot stubs already hold the original managed array.
                using var first = batch[0];
                return first.Obj is int[] given ? (words = given).Length : 0;
#endif
            }
        }
    }
}
