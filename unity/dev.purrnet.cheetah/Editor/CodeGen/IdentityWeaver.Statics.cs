// A simulated class's statics, woven. A static the simulation's code uses is the match's, kept in a singleton the
// lowering declares for the class (the facts' `statics`), and plain C# goes on reading the C# static itself:
// `scoreText.text = GameManager.Score.ToString();` in a HUD's Update. So that it reads the match's value with nothing
// written for it, the post-processor writes into each class with kept statics
//
//   static void <Purr>FillStatics(IntPtr value, IntPtr local, int[] at)
//
// which stores each static plain C# can be shown from the singleton's value (a [Local] one from its local fields),
// at the places the runtime found in the running game, and says it as the assembly loads with the singleton's name
// and the values' names, bytes and kinds (IdentityStatic.Class). Which statics plain code reads is read from the
// assembly's code, as an instance's fields are: `ldsfld`, `ldsflda`, and a static auto-property's `get_`. The ones
// the class's own assembly reads come first and are stored whenever the singleton changes; one another assembly reads
// is said by that assembly (IdentityStatic.Reads), and the runtime finds its place too. The runtime asks the match
// for the singleton only where some plain code reads a static of it, and calls the fill only in a frame where the
// singleton's bytes are another than the last it stored (Runtime/CSharp/PurrIdentities.Statics.cs).
//
// A static is laid as a field is (Lay): a number, a bool, an enum, a vector, text, an Entity, a reference to a
// simulated class (the class on the GameObject showing the entity), a list of those but text, a struct of them. One
// plain C# can't be shown (an array, a dictionary, a list of text or of structs, a class of the game's kept as a
// value) is said where it is read, once, and stays what it was declared as.
//
// Not filled: a static plain C# keeps for itself (`Instance = this;` in an `Awake` Unity runs), which the facts mark
// and IdentityFacts leaves out.

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        public const string FillStaticsName = "<Purr>FillStatics";

        // The statics of one class that the simulation keeps
        sealed class KeptStatics
        {
            public Identity Of;
            public string Singleton;  // Its name in the schema
            public readonly List<State> States = new List<State>();
            public List<Leaf> Shown;  // The values plain C# can be shown: those of the statics read first
            public int Read;
            public MethodDefinition Fill;
        }

        readonly List<KeptStatics> keptStatics = new List<KeptStatics>();
        // By field: this assembly's classes' kept statics
        readonly Dictionary<FieldDefinition, State> staticStates = new Dictionary<FieldDefinition, State>();
        // Another assembly's, by class and field, as this one's plain code reads them: null for one that is not kept
        readonly Dictionary<string, State> staticsElsewhere = new Dictionary<string, State>();
        readonly List<KeyValuePair<TypeReference, string>> staticsReadElsewhere = new List<KeyValuePair<TypeReference, string>>();
        TypeDefinition staticType, fillStaticsType;

        // Whether the assembly has something to say of statics with no class of its own: its plain code reads another's
        bool StaticsSaid => staticsReadElsewhere.Count > 0;

        // The kept statics of each class found, as the facts say them, each laid as a field is; then the code of the
        // classes' static properties, which plain code may call and the frame's scan of plain methods leaves out
        // (`public static int Top => Lead.count;` reads a static and a field as any plain method does)
        void FoundStatics()
        {
            staticType = api.GetType(Space + ".IdentityStatic");
            fillStaticsType = api.GetType(Space + ".IdentityFillStatics");
            // (an API from before statics were shown has neither: no static is found, and none is filled)
            foreach (var identity in ordered)
            {
                var said = identity.Facts;
                if (staticType == null || fillStaticsType == null || said == null || said.StaticsOf == null) continue;
                var kept = new KeptStatics { Of = identity, Singleton = said.StaticsOf };
                foreach (var fact in said.Statics)
                {
                    var field = identity.Type.Fields.FirstOrDefault(f => f.Name == fact.Key && f.IsStatic);
                    if (field == null || staticStates.ContainsKey(field)) continue;
                    var state = new State { Field = field, Name = fact.Name, Local = fact.Kind == "local" };
                    Lay(state);
                    kept.States.Add(state);
                    staticStates[field] = state;
                }
                if (kept.States.Count > 0) keptStatics.Add(kept);
            }
            foreach (var identity in ordered)
            {
                foreach (var method in identity.Type.Methods)
                {
                    if (method.HasBody && method.IsStatic && (method.IsGetter || method.IsSetter) && !Marked(method, "CompilerGeneratedAttribute", "System.Runtime.CompilerServices"))
                        Scan(method);
                }
            }
        }

        // Plain code reads a static of a simulated class at `instruction`: one the simulation keeps is stored from
        // the match from here on. This assembly's is among its class's read ones; another's is said to the runtime
        // as this assembly loads.
        void StaticRead(MethodDefinition method, Instruction instruction)
        {
            if (staticType == null || fillStaticsType == null) return;
            var code = instruction.OpCode.Code;
            TypeReference declaring;
            string name;
            if ((code == Code.Ldsfld || code == Code.Ldsflda) && instruction.Operand is FieldReference field)
            {
                declaring = field.DeclaringType;
                name = field.Name;
            }
            else if (code == Code.Call && instruction.Operand is MethodReference called && !called.HasThis && called.Parameters.Count == 0 && called.Name.StartsWith("get_", StringComparison.Ordinal))
            {
                // A static auto-property's field; a property with code has none, and its own code was scanned
                declaring = called.DeclaringType;
                name = "<" + called.Name.Substring(4) + ">k__BackingField";
            }
            else return;
            if (!IsIdentity(declaring)) return;
            var type = Resolve(declaring);
            var found = type?.Fields.FirstOrDefault(f => f.Name == name && f.IsStatic);
            if (found == null) return;
            State state;
            if (type.Module == module) staticStates.TryGetValue(found, out state);
            else state = StaticElsewhere(declaring, type, found);
            if (state == null) return;
            if (state.Leaves.Count > 0)
            {
                // The classes it refers to other entities by are followed, as a field's are
                if (!state.Read) Refers(state);
                state.Read = true;
                return;
            }
            if (state.Warned) return;
            state.Warned = true;
            Say(Codes.UnreadStatic, false, method, instruction, $"{type.Name}.{state.Name} is a simulated static. Plain C# only sees its declared value here, because it can't read {state.Lacks} yet. Keep what plain C# needs in a static of a supported type: {ShownKinds}");
        }

        // A static of another assembly's class, the first time this assembly's plain code reads it: what that
        // assembly's facts say of it, laid as its own fill lays it. Null where the simulation doesn't keep it.
        State StaticElsewhere(TypeReference declaring, TypeDefinition type, FieldDefinition field)
        {
            var key = declaring.FullName + "::" + field.Name;
            if (staticsElsewhere.TryGetValue(key, out var state)) return state;
            var said = elsewhere?.Of(type.FullName.Replace('/', '+'));
            IdentityFacts.Field fact = null;
            if (said != null && said.StaticsOf != null) fact = said.Statics.FirstOrDefault(f => f.Key == field.Name);
            if (fact != null)
            {
                state = new State { Field = field, Name = fact.Name, Local = fact.Kind == "local" };
                Lay(state);
                if (state.Leaves.Count > 0) staticsReadElsewhere.Add(new KeyValuePair<TypeReference, string>(declaring, fact.Name));
            }
            staticsElsewhere[key] = state;
            return state;
        }

        // Each class's fill, for one with a static plain C# can be shown: read by this assembly or not, since
        // another assembly's code may read it and can add nothing to this class
        void StaticFills()
        {
            foreach (var kept in keptStatics)
            {
                var laid = kept.States.Where(s => s.Leaves.Count > 0).ToList();
                kept.Shown = laid.Where(s => s.Read).Concat(laid.Where(s => !s.Read)).SelectMany(s => s.Leaves).ToList();
                kept.Read = kept.Shown.Count(l => l.Of.Read);
                if (kept.Shown.Count == 0) continue;
                kept.Fill = FillStatics(kept);
                changed = true;
            }
        }

        // static void <Purr>FillStatics(IntPtr value, IntPtr local, int[] at): each of the class's shown statics
        // stored from at[its index] in the singleton's value, a [Local] one's in its local fields: neither where
        // that is zero, and none whose place is negative (one no plain code reads, which the runtime looks up no
        // place for).
        MethodDefinition FillStatics(KeptStatics kept)
        {
            var fill = new MethodDefinition(FillStaticsName, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            fill.Parameters.Add(new ParameterDefinition("value", ParameterAttributes.None, module.TypeSystem.IntPtr));
            fill.Parameters.Add(new ParameterDefinition("local", ParameterAttributes.None, module.TypeSystem.IntPtr));
            fill.Parameters.Add(new ParameterDefinition("at", ParameterAttributes.None, new ArrayType(module.TypeSystem.Int32)));
            var body = fill.Body;
            body.InitLocals = true;
            var row = Variable(body, module.TypeSystem.IntPtr);
            var place = Variable(body, module.TypeSystem.Int32);
            var il = body.GetILProcessor();
            ListLocals lists = null;
            // The match's values, then this machine's: row = value (local); if (row != 0) { each stored }
            for (var local = 0; local < 2; local++)
            {
                if (!kept.Shown.Any(l => l.Of.Local == (local == 1))) continue;
                var none = Instruction.Create(OpCodes.Nop);
                il.Emit(local == 1 ? OpCodes.Ldarg_1 : OpCodes.Ldarg_0);
                il.Emit(OpCodes.Stloc, row);
                il.Emit(OpCodes.Ldloc, row);
                il.Emit(OpCodes.Brfalse, none);
                for (var f = 0; f < kept.Shown.Count; f++)
                {
                    var leaf = kept.Shown[f];
                    // An element's value is stored with its list's element
                    if (leaf.Of.Local != (local == 1) || leaf.In != null) continue;
                    var after = Instruction.Create(OpCodes.Nop);
                    // place = at[f]; if (place >= 0) { ... }
                    il.Emit(OpCodes.Ldarg_2);
                    il.Emit(OpCodes.Ldc_I4, f);
                    il.Emit(OpCodes.Ldelem_I4);
                    il.Emit(OpCodes.Stloc, place);
                    None(il, place, leaf, after);
                    var shown = kept.Shown;
                    if (leaf.List != null)
                        StoreList(il, lists ??= new ListLocals(body, module), leaf, null, row, place, sub =>
                        {
                            il.Emit(OpCodes.Ldarg_2);
                            il.Emit(OpCodes.Ldc_I4, shown.IndexOf(sub));
                            il.Emit(OpCodes.Ldelem_I4);
                        });
                    else
                    {
                        Owner(il, null, leaf);
                        il.Emit(OpCodes.Ldloc, row);
                        il.Emit(OpCodes.Ldloc, place);
                        switch (leaf.Kind)
                        {
                        case AsBytes:
                            il.Emit(OpCodes.Add);
                            il.Emit(OpCodes.Unaligned, (byte)1);
                            il.Emit(OpCodes.Ldobj, module.ImportReference(leaf.Type));
                            break;
                        case AsWhole:
                            il.Emit(OpCodes.Call, Api("Integer", 2));
                            Narrow(il, leaf.Whole);
                            break;
                        case AsCollection:
                            Current(il, null, leaf);
                            il.Emit(OpCodes.Call, Generic("Collection", 3, leaf.Type));
                            break;
                        case AsReference:
                            Current(il, null, leaf);
                            il.Emit(OpCodes.Call, Referring(leaf.Type));
                            break;
                        case AsPlayer:
                            il.Emit(OpCodes.Call, Api("Player", 2));
                            break;
                        case AsLetter:
                            il.Emit(OpCodes.Call, Api("Character", 2));
                            break;
                        default:
                            Current(il, null, leaf);
                            il.Emit(OpCodes.Call, Api("Text", 3));
                            break;
                        }
                        il.Emit(Stores(leaf), Last(leaf));
                    }
                    il.Append(after);
                }
                il.Append(none);
            }
            il.Emit(OpCodes.Ret);
            kept.Of.Type.Methods.Add(fill);
            return fill;
        }

        // What holds a static's value: nothing for the static itself, and for a field of a struct it holds, the
        // struct by its address (what Owner is to an instance's)
        void StaticOwner(ILProcessor il, Leaf leaf)
        {
            if (leaf.Path.Length > 1) il.Emit(OpCodes.Ldsflda, Field(leaf.Path[0]));
            for (var k = 1; k + 1 < leaf.Path.Length; k++) il.Emit(OpCodes.Ldflda, Field(leaf.Path[k]));
        }

        // How a value is loaded and stored where it is: a static itself by its own two instructions
        static OpCode Loads(Leaf leaf) => leaf.Path.Length == 1 && leaf.Path[0].Field.IsStatic ? OpCodes.Ldsfld : OpCodes.Ldfld;

        static OpCode Stores(Leaf leaf) => leaf.Path.Length == 1 && leaf.Path[0].Field.IsStatic ? OpCodes.Stsfld : OpCodes.Stfld;

        // Said as the assembly loads, in its registration: each class's kept statics with their fill, and each static
        // of another assembly's class this one's plain code reads
        void SayStatics(ILProcessor il, MethodReference typeOf)
        {
            if (staticType == null || fillStaticsType == null) return;
            foreach (var kept in keptStatics)
            {
                if (kept.Fill == null) continue;
                // IdentityStatic.Class(typeof(C), singleton, values, sizes, kinds, read, new IdentityFillStatics(null, &fill));
                il.Emit(OpCodes.Ldtoken, kept.Of.Type);
                il.Emit(OpCodes.Call, typeOf);
                il.Emit(OpCodes.Ldstr, kept.Singleton);
                Values(il, kept.Shown);
                il.Emit(OpCodes.Ldc_I4, kept.Read);
                var constructor = new MethodReference(".ctor", module.TypeSystem.Void, module.ImportReference(fillStaticsType)) { HasThis = true };
                constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.Object));
                constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
                il.Emit(OpCodes.Ldnull);
                il.Emit(OpCodes.Ldftn, kept.Fill);
                il.Emit(OpCodes.Newobj, constructor);
                il.Emit(OpCodes.Call, module.ImportReference(staticType.Methods.First(m => m.Name == "Class" && m.Parameters.Count == 7)));
            }
            foreach (var read in staticsReadElsewhere)
            {
                il.Emit(OpCodes.Ldtoken, module.ImportReference(read.Key));
                il.Emit(OpCodes.Call, typeOf);
                il.Emit(OpCodes.Ldstr, read.Value);
                il.Emit(OpCodes.Call, module.ImportReference(staticType.Methods.First(m => m.Name == "Reads" && m.Parameters.Count == 2)));
            }
        }
    }
}
