// What the package writes into a game's compiled assembly for its simulated classes (classes deriving
// SimulatedIdentity), so the game's source says none of it. For each class:
//
//   - [DisallowMultipleComponent], and [RequireComponent(typeof(X))] for each component its code needs on its entity
//     (the lowering's facts say which), so Unity's editor adds and keeps what the simulation would refuse without;
//   - a static fill that stores this frame's values of the fields plain C# reads, for every instance that shows an
//     entity, which the runtime runs before any Update. Which fields those are is read from the assembly's code: a
//     field no plain method loads is never stored, and a class none of whose fields are read has no fill. A field is
//     one value or several: a struct of the game's own is each of its fields, a list is filled where it is, and a
//     field of another simulated class's type is that class on the GameObject showing the entity it names;
//   - each [Command] method's body replaced by one that sends the command to the match, writing each value where the
//     running game has it, with nothing allocated;
//   - GetComponent<T>() and TryGetComponent<T>() of a simulated class, in plain code, answered for the entity: null
//     where it has lost the component. An Entity's own GetComponent<T>(), TryGetComponent<T>() and HasComponent<T>()
//     too, which throw as the API has them;
//   - a write of a [Local] field in plain code followed by a call that says so, where the simulation's own code
//     reads the field: the runtime writes it into the simulation's local fields before the next frame's views run;
//   - each method the simulation runs ([Simulate], [On<T>], [View]) renamed, so Unity sends it no message by its name:
//     `[Simulate] void Update()` is the simulation's alone (IdentityMessages.cs).
//
// The woven code calls PurrNet.Cheetah.IdentityWeave (Runtime/Api/PurrNet.Cheetah.Identity.Host.cs), and says
// each class to it as the assembly loads. This file and IdentityFacts.cs use Mono.Cecil alone, so they are tested
// outside Unity (unity/tests/weaver); PurrPostProcessor.cs is Unity's way in.

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    // What the post-processor says of the code it read: Unity's Console has it at the file and line
    public sealed class WeaveMessage
    {
        public bool Error;
        public string Code = IdentityWeaver.Codes.Failed; // PCS0600 to PCS0699, the post-processor's
        public string Text;
        public string File;
        public int Line, Column;
    }

    public sealed partial class IdentityWeaver
    {
        public const string ApiAssembly = "PurrNet.Cheetah.Api";
        public const string WovenSpace = "PurrNet.Cheetah.Woven", WovenType = "Identities", WovenMethod = "Register";
        public const string FillName = "<Purr>Fill", FillAnyName = "<Purr>FillAny", PutName = "<Purr>Put", CommandPrefix = "<Purr>";

        const string Space = "PurrNet.Cheetah";
        const string Base = Space + ".SimulatedIdentity";
        // IdentityWeave's: how a value is laid out against C#'s
        const int AsBytes = 0, AsWhole = 1, AsText = 2, AsNone = 3, AsReference = 4, AsRow = 5, AsPlayer = 6, AsFields = 7, AsLetter = 9, AsList = 16, InLocal = 32;
        const int AsCollection = 8;
        const string ListName = "System.Collections.Generic.List`1";
        const string ShownKinds = "numbers, bools, enums, characters, text, Unity and Unity.Mathematics vectors, Entity, references to simulated classes and to a PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar, PurrAnimator, PurrNavMeshAgent, NavMeshObstacle, NavMeshLink, Tilemap, Grid, PurrCharacterController, PurrCharacterController2D or CharacterController, ScriptableObject and tile assets, your own structs and classes, and arrays, lists, queues, stacks, dictionaries and sets of them";

        // A field of a simulated class that is the simulation's: the match's state, or this machine's ([Local])
        sealed class State
        {
            public FieldDefinition Field;
            public ParameterDefinition Argument; // A command payload uses the same struct and list layout as a field
            public string Name;          // In the component
            public bool Local;           // [Local]: among the component's local fields
            public int Bit = -1;         // ...and its number among the class's [Local] fields, which a write of it says
            public bool Stored = true;   // What the simulation runs may change it, so plain C# reading it is shown the frame's
            public bool Wanted;          // Local, and what the simulation runs reads it: a write of it in plain C# is sent
            public readonly List<Leaf> Leaves = new List<Leaf>(); // Its values; none: one plain C# isn't shown
            public string Lacks;         // ...and what it is, for what is said where it is read
            public bool Read;            // Plain C# of this assembly reads it
            public bool Warned, WarnedWrite;

            // A write of it in plain C# is sent to the simulation: every value of it is one a write can pass
            public bool Sent => Wanted && Bit >= 0 && Bit < 64 && Leaves.Count > 0 && !Leaves.Any(l => l.List != null || l.Kind == AsCollection);
        }

        // A field on the way to a value. `Of`: the generic struct it's a field of (Slot<int>), null in any other
        readonly struct Hop
        {
            public readonly FieldDefinition Field;
            public readonly GenericInstanceType Of;

            public Hop(FieldDefinition field, GenericInstanceType of = null)
            {
                Field = field;
                Of = of;
            }

            // The field's type, with what its struct is of in place of the struct's own T
            public TypeReference Type => Concrete(Field.FieldType, Of);
        }

        static TypeReference Concrete(TypeReference type, GenericInstanceType of)
        {
            if (of == null) return type;
            if (type is GenericParameter own) return own.Type == GenericParameterType.Type ? of.GenericArguments[own.Position] : type;
            if (type is ArrayType array) return new ArrayType(Concrete(array.ElementType, of), array.Rank);
            if (!(type is GenericInstanceType generic)) return type;
            var made = new GenericInstanceType(generic.ElementType);
            foreach (var argument in generic.GenericArguments) made.GenericArguments.Add(Concrete(argument, of));
            return made;
        }

        // One value of a field: the field itself, or a field of a struct of the game's own it holds, however deep
        sealed class Leaf
        {
            public State Of;
            public Hop[] Path;                // The fields down to it, the class's own first
            public string Name;               // In the schema, a struct's by its path: stats.speed
            public int Kind = AsNone;         // AsBytes, AsWhole, AsText, AsReference, AsRow, AsPlayer or AsLetter: a list's, each element's
            public int Size;                  // Its bytes, where they are the same everywhere; -1: asked of the runtime (sizeof)
            public MetadataType Whole;        // An enum's own number
            public TypeReference Type;        // The value's type: a list's, each element's
            public FieldDefinition Kept;      // Of one read whole (AsCollection): the field with what the last frame stored
            public GenericInstanceType List;  // The List<T> it is, where it is one
            // A list of structs of the game's own (Kind AsFields): the values of each element, after it among the
            // class's values, each named `posts[].x` and found by the running game inside the element; and the list a
            // value of an element is of, whose Path starts at the element's own field
            public readonly List<Leaf> Subs = new List<Leaf>();
            public Leaf In;

            public int Kinds => Kind | (List != null ? AsList : 0) | (Of.Local ? InLocal : 0);
            public int Bytes => Kind == AsBytes ? Size : Kind == AsWhole ? Number(Whole) : Kind == AsReference ? 16 : 0;
        }

        sealed class Identity
        {
            public TypeDefinition Type;
            public IdentityFacts.Identity Facts;
            public string Component;
            public readonly List<State> States = new List<State>();
            public List<Leaf> Shown; // The values plain C# can be shown: those of the fields read first
            public int Read;
            public List<Leaf> Sent;  // The values of its [Local] fields a write in plain C# sends
            public bool Plain;
            public MethodDefinition Fill, FillAny, Put, ClearLocals;
        }

        readonly ModuleDefinition module;
        readonly IdentityFacts facts;
        readonly IdentityFacts elsewhere; // What is said of other assemblies' classes: the facts', or those read for an assembly with none
        readonly List<WeaveMessage> said;
        readonly Dictionary<string, bool> identityByName = new Dictionary<string, bool>();
        readonly Dictionary<TypeReference, bool> identityByReference = new Dictionary<TypeReference, bool>();
        readonly Dictionary<TypeDefinition, bool> simulatedTypes = new Dictionary<TypeDefinition, bool>();
        readonly Dictionary<string, bool> rowByName = new Dictionary<string, bool>();
        readonly Dictionary<TypeDefinition, Identity> identities = new Dictionary<TypeDefinition, Identity>();
        readonly List<Identity> ordered = new List<Identity>();
        // By field: this assembly's classes', and another assembly's [Local] ones as its plain code writes them
        readonly Dictionary<FieldDefinition, State> states = new Dictionary<FieldDefinition, State>();
        readonly HashSet<MethodDefinition> lowered = new HashSet<MethodDefinition>();
        readonly List<KeyValuePair<TypeReference, string>> readElsewhere = new List<KeyValuePair<TypeReference, string>>();
        readonly HashSet<string> readElsewhereSeen = new HashSet<string>();
        readonly List<TypeReference> asked = new List<TypeReference>();
        readonly HashSet<string> askedSeen = new HashSet<string>();
        readonly List<TypeReference> written = new List<TypeReference>();
        readonly HashSet<string> writtenSeen = new HashSet<string>();
        ModuleDefinition api;
        TypeDefinition weave, commandType, workerType, fillType, putType;
        bool changed;

        IdentityWeaver(ModuleDefinition module, IdentityFacts facts, List<WeaveMessage> said, IdentityFacts others)
        {
            this.module = module;
            this.facts = facts;
            this.said = said;
            elsewhere = facts ?? others;
        }

        // Weaves `module`, an assembly compiled against the API (its resolver finds PurrNet.Cheetah.Api). `facts` is
        // the lowering's file for it, or null where there is none: the classes are then stamped with no
        // [RequireComponent], and named as the lowering names a class with no facts to say otherwise. `others` is what
        // the other assemblies' files say (IdentityFacts.Others), for an assembly with none of its own. True where the
        // module was changed. `player` is a player's compile, `release` one that is no Development Build.
        // `project` is Unity's project folder, whole: what is said of a file in it names the file from there.
        public static bool Weave(ModuleDefinition module, IdentityFacts facts, List<WeaveMessage> said, IdentityFacts others = null, bool release = false, bool player = false, string project = null)
        {
            var woven = new IdentityWeaver(module, facts, said, others) { release = release, project = project }.Run();
            return (player && LeaveOutMarks(module)) || woven;
        }

        string project; // Unity's project folder, which the files of what is said are named from
        bool release; // A player's compile that is no Development Build: nothing of what is [Dev] (IdentityWeaver.Dev.cs)

        bool Run()
        {
            if (module.GetType(WovenSpace, WovenType) != null) return false; // Woven already
            if (release) LeaveOutDev();
            // The API among what the assembly was compiled against, which its own references needn't name: a script
            // that reads a simulated class of another assembly names that class and nothing of the API's
            var reference = module.AssemblyReferences.FirstOrDefault(r => r.Name == ApiAssembly) ?? new AssemblyNameReference(ApiAssembly, new Version(0, 0, 0, 0));
            api = Resolve(reference)?.MainModule;
            weave = api?.GetType(Space + ".IdentityWeave");
            commandType = api?.GetType(Space + ".IdentityCommand");
            workerType = api?.GetType(Space + ".IdentityWorker");
            fillType = api?.GetType(Space + ".IdentityFill`1");
            putType = api?.GetType(Space + ".IdentityPut`1");
            // An API from before the post-processor, or from before it wrote this: nothing to call
            if (weave == null || commandType == null || fillType == null || putType == null) return changed;

            foreach (var type in module.GetTypes())
            {
                foreach (var method in type.Methods)
                {
                    if (Marked(method, "CommandAttribute") && Marked(method, "LocalAttribute"))
                    {
                        // Only the console references this ordinary method. Keep it through player stripping.
                        var preserve = UnityType("PreserveAttribute", "UnityEngine.Scripting")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 0);
                        if (preserve != null && !Marked(method, "PreserveAttribute", "UnityEngine.Scripting"))
                        {
                            method.CustomAttributes.Add(new CustomAttribute(module.ImportReference(preserve)));
                            changed = true;
                        }
                        continue;
                    }
                    if (Marked(method, "SimulateAttribute") || Marked(method, "OnAttribute`1") || Marked(method, "ViewAttribute") || Marked(method, "CommandAttribute")) lowered.Add(method);
                }
            }
            Unlower(); // The [View] and [On<T>, Local] methods that are plain C# (IdentityWeaver.Views.cs)
            LoweredHelpers(); // Helpers on simulated classes reached only from simulated methods are not plain C#
            foreach (var type in module.GetTypes().ToList())
            {
                // A class under another simulated class is one too, and an abstract one is a component as any
                // (a Weapon's fields are on every Aura's entity)
                if (type.IsClass && !type.HasGenericParameters && Simulated(type) && !(release && Developed(type))) Found(type);
            }
            FoundStatics(); // The classes' statics the simulation keeps (IdentityWeaver.Statics.cs)
            ScanPlain();
            if (ordered.Count > 0 && facts == null)
                Say(Codes.NoFacts, false, null, null, $"{module.Assembly.Name.Name} compiled without Library/Purr/csharp/{module.Assembly.Name.Name}.identities.json, so its simulated classes get no [RequireComponent]. Reimport one of its scripts to compile it again");
            foreach (var identity in ordered)
            {
                if (identity.Facts != null) Halves(identity);
            }
            foreach (var identity in ordered) Fills(identity);
            StaticFills();
            foreach (var type in module.GetTypes().ToList())
            {
                foreach (var method in type.Methods.ToList())
                {
                    if (method.HasBody && Marked(method, "CommandAttribute") && !Marked(method, "LocalAttribute")) Command(method);
                    if (method.HasBody && Marked(method, "WorkerAttribute")) Worker(method);
                    if (method.HasBody && Marked(method, "NativeAttribute") && !Marked(method, "ViewAttribute")) Native(method);
                }
            }
            foreach (var identity in ordered) Stamp(identity);
            foreach (var identity in ordered) Save(identity);
            Views();
            if (ordered.Count > 0 || readElsewhere.Count > 0 || asked.Count > 0 || written.Count > 0 || StaticsSaid || subscribedEvents.Count > 0 || staticViewCalls.Count > 0 || viewCallsPlayed.Count > 0 || (facts != null && facts.NativePasses > 0)) Registration();
            // Last, so all of the above knew each method by the name its source has: Unity is left none of the
            // simulation's methods to send a message to (IdentityMessages.cs)
            // (A [View] or [On<T>, Local] that is plain C# keeps its name: plain C# may call it)
            if (IdentityMessages.Hide(module, moved)) changed = true;
            return changed;
        }

        // Every method that is plain C#, looked through. What only the match calls comes last, so that what is said once is
        // said where plain C# has it (IdentityWeaver.MatchOnly.cs)
        void ScanPlain()
        {
            foreach (var only in matchOnly.Count > 0 ? new[] { false, true } : new[] { false })
            {
                scansMatchOnly = only;
                foreach (var type in module.GetTypes().ToList())
                {
                    foreach (var method in type.Methods)
                    {
                        if (!method.HasBody || matchOnly.Contains(method) != only) continue;
                        // A property's accessors the class's author wrote are code as any, which plain code may call: what
                        // they read is shown, and a [Local] field a setter writes is said written there. So is an
                        // auto-property's setter, the compiler's, which writes a `[field: Local]`
                        if (Plain(method) || ((method.IsGetter || method.IsSetter) && !method.IsStatic && identities.ContainsKey(type)
                                              && (method.IsSetter || !Marked(method, "CompilerGeneratedAttribute", "System.Runtime.CompilerServices"))))
                            Scan(method);
                    }
                }
            }
            scansMatchOnly = false;
        }

        // ---- What the assembly has ----

        void Found(TypeDefinition type)
        {
            var identity = new Identity { Type = type };
            var metadata = type.FullName.Replace('/', '+');
            if (facts != null) facts.ByClass.TryGetValue(metadata, out identity.Facts);
            // As the lowering names a class's component: its namespace's and its own
            identity.Component = identity.Facts?.Name ?? (string.IsNullOrEmpty(Outermost(type).Namespace) ? type.Name : Outermost(type).Namespace + "." + type.Name);
            if (identity.Facts != null)
            {
                foreach (var fact in identity.Facts.Fields)
                {
                    if ((fact.Kind != "state" && fact.Kind != "local") || fact.Key == null) continue;
                    var field = type.Fields.FirstOrDefault(f => f.Name == fact.Key && !f.IsStatic);
                    if (field == null) continue;
                    var state = new State { Field = field, Name = fact.Name ?? Named(field), Local = fact.Kind == "local" };
                    // A tag the match keeps as a number is the object's own value to plain C#, said where it is read
                    if (fact.Tag) state.Lacks = "the text of tag fields";
                    if (state.Local) Uses(state, fact.Lowered);
                    identity.States.Add(state);
                }
            }
            else
            {
                // With no facts, by the lowering's own rule: an instance field is the simulation's unless it is one
                // of Unity's objects (a simulated class is a reference to its entity, and a ScriptableObject of the
                // game's a row of its data type), and this machine's where it is [Local]
                foreach (var field in type.Fields)
                {
                    if (field.IsStatic || field.IsLiteral || (UnityObject(field.FieldType) && !IsReference(field.FieldType) && !IsRow(field.FieldType))) continue;
                    // (The copies the generated part keeps of the fields its kept lines follow are no fields of the game's)
                    if (field.Name.StartsWith(GeneratedPrefix, StringComparison.Ordinal)) continue;
                    var state = new State { Field = field, Name = Named(field), Local = Local(type, field) };
                    if (state.Local) Uses(state, null);
                    identity.States.Add(state);
                }
            }
            foreach (var state in identity.States)
            {
                if (state.Local) state.Bit = LocalBit(state.Field);
                // An AnimationCurve or a Gradient is its keys, which the match never changes (the lowering's PCS0567):
                // the object Unity made of the Inspector's keys is the match's value, so no frame stores over it. A
                // PhysicsMaterial2D is the asset the Inspector named, which no code of the match sets either
                if (Unchanged(state.Field.FieldType)) state.Stored = false;
                if (state.Lacks == null) Lay(state);
                states[state.Field] = state;
            }
            foreach (var method in type.Methods)
            {
                // What the class's generated part has of its shown lines is plain code the runner calls, where a line
                // is shown: it is none of the class's own (an Update), for which the frame goes through the class
                if (method.HasBody && !method.IsStatic && Plain(method) && !Generated(method)) identity.Plain = true;
            }
            identities[type] = identity;
            ordered.Add(identity);
        }

        // ---- The two halves of a class's shown lines ----

        // A class's shown lines are written twice by one compile: the lowering takes them out of the simulation and
        // records each (the facts' `shown`: a line shown once with the number the game's event carries for it and
        // how many values it is handed, a line kept true with the fields it follows), and the generator writes them
        // back as plain C# in a part of the class (`Purr__Once<n>` with its number in the constant `Purr__Line<n>`,
        // `Purr__Kept<n>` with a copy `Purr__kept_<field>` of each field followed, IShownOnce and IShownKept).
        // The game is built from the first and Unity runs the second, so a build in which they disagree would play
        // a line with another line's values, or none: it is refused here, with what to do, and nothing is guessed.
        const string OnceInterface = Space + ".IShownOnce", KeptInterface = Space + ".IShownKept";
        const string GeneratedPrefix = "Purr__", OncePrefix = "Purr__Once", KeptPrefix = "Purr__Kept", LinePrefix = "Purr__Line", CopyPrefix = "Purr__kept_";

        // Whether a method is the generated part's: a line's method, or what the runner calls of the two interfaces
        static bool Generated(MethodDefinition method)
        {
            if (method.Name.StartsWith(GeneratedPrefix, StringComparison.Ordinal)) return true;
            foreach (var of in method.Overrides)
            {
                var name = of.DeclaringType.FullName;
                if (name == OnceInterface || name == KeptInterface) return true;
            }
            return false;
        }

        static bool Implements(TypeDefinition type, string name) => type.Interfaces.Any(i => i.InterfaceType.FullName == name);

        // One message a class: the first thing the two disagree in, by the record and then by the class
        void Halves(Identity identity)
        {
            var type = identity.Type;
            var record = identity.Facts.Shown;
            foreach (var line in record)
            {
                var plays = type.Methods.FirstOrDefault(m => m.Name == line.Plays && !m.IsStatic);
                string differs = null;
                if (plays == null) differs = $"the compiled class has no `{line.Plays}` to run it";
                else if (line.Once)
                {
                    var number = line.Plays.StartsWith(OncePrefix, StringComparison.Ordinal) ? type.Fields.FirstOrDefault(f => f.Name == LinePrefix + line.Plays.Substring(OncePrefix.Length)) : null;
                    if (plays.Parameters.Count != line.Values) differs = $"the game sends {Count(line.Values, "value")}, but the compiled `{line.Plays}` takes {plays.Parameters.Count}";
                    else if (number == null || !number.HasConstant || !(number.Constant is int)) differs = $"the compiled class has no number for `{line.Plays}`";
                    else if ((int)number.Constant != line.Id) differs = $"the game sends line {line.Id}, but the compiled `{line.Plays}` plays line {(int)number.Constant}";
                    else if (!Implements(type, OnceInterface)) differs = "the compiled class isn't an IShownOnce";
                }
                else
                {
                    var missing = line.Follows.FirstOrDefault(f => !type.Fields.Any(field => field.Name == CopyPrefix + f && !field.IsStatic));
                    if (plays.Parameters.Count != 0) differs = $"the compiled `{line.Plays}` takes values, but should take none";
                    else if (missing != null) differs = $"the compiled class keeps no copy of `{missing}`";
                    else if (!Implements(type, KeptInterface)) differs = "the compiled class isn't an IShownKept";
                }
                if (differs == null) continue;
                Disagrees(identity, line.Method, $"the {(line.Once ? "line shown once" : "line kept true")} at line {line.Line} of `{line.Method}`: {differs}");
                return;
            }
            foreach (var method in type.Methods)
            {
                if (!method.Name.StartsWith(OncePrefix, StringComparison.Ordinal) && !method.Name.StartsWith(KeptPrefix, StringComparison.Ordinal)) continue;
                if (record.Any(l => l.Plays == method.Name)) continue;
                Disagrees(identity, null, $"the compiled class has `{method.Name}`, which isn't in the file");
                return;
            }
        }

        static string Count(int count, string what) => count == 1 ? "1 " + what : count + " " + what + "s";

        void Disagrees(Identity identity, string method, string what)
        {
            var name = module.Assembly.Name.Name;
            // Said at the method the line is written in, where the assembly says where that is
            var at = method == null ? null : identity.Type.Methods.FirstOrDefault(m => m.Name == method && m.DebugInformation.HasSequencePoints);
            Say(Codes.Mismatched, true, at, null, $"{identity.Type.Name}'s Views and raises don't match Library/Purr/csharp/{name}.identities.json: {what}. Reimport a script of {name} to compile it again. If this stays, delete Library/Purr/csharp and Library/Bee, reopen the project and report it");
        }

        static TypeDefinition Outermost(TypeDefinition type)
        {
            while (type.DeclaringType != null) type = type.DeclaringType;
            return type;
        }

        // A field's name in its component: a property's, for the field the compiler made of one
        static string Named(FieldReference field)
        {
            var name = field.Name;
            return name.Length > 1 && name[0] == '<' && name.EndsWith(">k__BackingField", StringComparison.Ordinal) ? name.Substring(1, name.Length - 17) : name;
        }

        static bool Local(TypeDefinition type, FieldDefinition field)
        {
            if (Marked(field, "LocalAttribute")) return true;
            var named = Named(field);
            if (named == field.Name) return false;
            var property = type.Properties.FirstOrDefault(p => p.Name == named);
            return property != null && Marked(property, "LocalAttribute");
        }

        // A [Local] field's number among its class's, as the class's own metadata has them, after those of every
        // class above it (a Harvester's after its Unit's): the same to every assembly whose code writes it, with
        // nothing but the classes to read, and one numbering for all of an object's classes, whose writes it keeps
        // in one set of bits (PurrIdentities.Send hands each class's put the same bits)
        int LocalBit(FieldDefinition field)
        {
            var type = field.DeclaringType;
            var bit = 0;
            var depth = 0;
            for (var above = type.BaseType == null ? null : Resolve(type.BaseType); above != null && above.FullName != Base && depth < 64; above = above.BaseType == null ? null : Resolve(above.BaseType), depth++)
            {
                foreach (var other in above.Fields)
                {
                    if (!other.IsStatic && Local(above, other)) bit++;
                }
            }
            foreach (var other in type.Fields)
            {
                if (other == field) return bit;
                if (!other.IsStatic && Local(type, other)) bit++;
            }
            return -1;
        }

        // What the simulation's own code does with a [Local] field, as the lowering says ("none", "read", "write",
        // "both"; null where nothing says, which is taken as both): one it never writes is plain C#'s own value,
        // which no frame stores over, and one it never reads is sent nowhere
        static void Uses(State state, string lowered)
        {
            state.Stored = lowered == null || lowered == "write" || lowered == "both";
            state.Wanted = lowered == null || lowered == "read" || lowered == "both";
        }

        // The values of a field plain C# can be shown (state.Leaves), or none and what it lacks
        void Lay(State state)
        {
            var type = state.Field.FieldType;
            if (Lay(state, type, new List<Hop> { new Hop(state.Field) }, state.Name, 0)) return;
            state.Leaves.Clear();
            // ...or whole, by what holds it: an object of the game's, an array, a queue (IdentityWeaver.Objects.cs)
            state.Lacks = Unshown(type);
            if (state.Lacks == null) state.Leaves.Add(new Leaf { Of = state, Path = new[] { new Hop(state.Field) }, Name = state.Name, Type = type, Kind = AsCollection });
        }

        // A value is itself (a number, a bool, a vector, an enum, text, a reference to another entity by its class,
        // an asset of a ScriptableObject of the game's), a list, a map, a set, or each field of a struct of
        // the game's own, however deep. Where one of a struct's isn't shown, none of the field is: a struct half this
        // frame's would be no value of the match's.
        bool Lay(State state, TypeReference type, List<Hop> path, string name, int depth, Leaf within = null)
        {
            var leaf = new Leaf { Of = state, Path = path.ToArray(), Name = name, Type = type, In = within };
            leaf.Kind = Laid(type, out leaf.Size, out leaf.Whole);
            if (leaf.Kind == AsNone && (IsReference(type) || IsBody(type))) leaf.Kind = AsReference;
            if (leaf.Kind == AsNone && IsRow(type)) leaf.Kind = AsRow;
            if (leaf.Kind != AsNone)
            {
                state.Leaves.Add(leaf);
                within?.Subs.Add(leaf);
                return true;
            }
            if (within == null && (IsCoded(type) || type is GenericInstanceType many && many.ElementType.FullName == ListName && HoldsCoded(many.GenericArguments[0], depth)))
            {
                leaf.Kind = AsCollection;
                state.Leaves.Add(leaf);
                return true;
            }
            if (state.Argument != null && type is ArrayType array && array.IsVector)
            {
                // The lowering gives a variable-length array the layout of List<T>. The emitted loop still
                // indexes the actual array and never constructs a list.
                var list = new GenericInstanceType(new TypeReference("System.Collections.Generic", "List`1", module, module.TypeSystem.CoreLibrary));
                list.GenericArguments.Add(array.ElementType);
                type = list;
            }
            if (type.IsArray)
            {
                state.Lacks = "arrays";
                return false;
            }
            if (type is GenericInstanceType generic && !OwnGeneric(type))
            {
                // Keep the bulk list path for plain elements. Text lists, maps and sets use the
                // packet codecs that already read the same fields inside a component struct.
                if (within == null && (generic.ElementType.FullName == "System.Collections.Generic.Dictionary`2" ||
                    generic.ElementType.FullName == "System.Collections.Generic.HashSet`1" ||
                    (generic.ElementType.FullName == ListName && generic.GenericArguments[0].MetadataType == MetadataType.String)))
                {
                    if (state.Argument == null && Unshown(type) is string lacks)
                    {
                        state.Lacks = lacks;
                        return false;
                    }
                    leaf.Kind = AsCollection;
                    state.Leaves.Add(leaf);
                    return true;
                }
                if (generic.ElementType.FullName != ListName || generic.GenericArguments.Count != 1)
                {
                    state.Lacks = generic.ElementType.Name.StartsWith("List`", StringComparison.Ordinal) ? "lists" : type.Name + " values";
                    return false;
                }
                var element = generic.GenericArguments[0];
                if (within != null)
                {
                    state.Lacks = "lists inside the structs of a list (" + within.Type.Name + "." + Named(path[path.Count - 1].Field) + ")";
                    return false;
                }
                leaf.Kind = Laid(element, out leaf.Size, out leaf.Whole);
                if (leaf.Kind == AsNone && (IsReference(element) || IsBody(element))) leaf.Kind = AsReference;
                if (leaf.Kind == AsNone && IsRow(element)) leaf.Kind = AsRow;
                // A list of structs of the game's own: each element's values, found inside the game's element
                var own = leaf.Kind == AsNone && element.IsValueType && !element.IsGenericParameter && (!element.IsGenericInstance || OwnGeneric(element)) ? Resolve(element) : null;
                if (own != null && !own.IsEnum && Own(own) && depth < 6)
                {
                    leaf.Kind = AsFields;
                    leaf.Type = element;
                    leaf.List = generic;
                    state.Leaves.Add(leaf);
                    var held = false;
                    foreach (var field in own.Fields)
                    {
                        if (field.IsStatic) continue;
                        held = true;
                        var hop = new Hop(field, element as GenericInstanceType);
                        if (!Lay(state, hop.Type, new List<Hop> { hop }, name + "[]." + Named(field), depth + 1, leaf)) return false;
                    }
                    if (!held) state.Lacks = "lists of empty structs (" + element.Name + ")";
                    return held;
                }
                if (leaf.Kind == AsText || leaf.Kind == AsNone)
                {
                    state.Lacks = leaf.Kind == AsText ? "lists of text" : element.IsArray || element.Name.StartsWith("List`", StringComparison.Ordinal) ? "lists of lists"
                        : element.IsValueType ? "lists of your own structs (" + element.Name + ")" : "lists of " + element.Name;
                    return false;
                }
                leaf.Type = element;
                leaf.List = generic;
                state.Leaves.Add(leaf);
                return true;
            }
            var found = type.IsValueType && !type.IsGenericParameter ? Resolve(type) : null;
            if (found == null || found.IsEnum || (found.HasGenericParameters && !OwnGeneric(type)) || depth >= 6 || !Own(found))
            {
                state.Lacks = type.IsValueType ? "structs that hold more than numbers (" + type.Name + ")" : type.Name + " values";
                return false;
            }
            var any = false;
            foreach (var field in found.Fields)
            {
                if (field.IsStatic) continue;
                any = true;
                var hop = new Hop(field, type as GenericInstanceType);
                path.Add(hop);
                if (!Lay(state, hop.Type, path, name + "." + Named(field), depth + 1, within)) return false;
                path.RemoveAt(path.Count - 1);
            }
            if (!any) state.Lacks = "empty structs (" + type.Name + ")";
            return any;
        }

        // The API's structs that C# keeps otherwise than the match does: each is read whole, by a codec of its own
        // (Runtime/CSharp/PurrNavigationValues.cs)
        static bool IsCoded(TypeReference type) => type.DeclaringType?.FullName == Space + ".Navigation" && (type.Name == "Link" || type.Name == "OffMeshLinkData");

        // ...and a struct of the game's own that has one, however deep
        bool HoldsCoded(TypeReference type, int depth)
        {
            if (IsCoded(type)) return true;
            if (depth >= 6 || !type.IsValueType || type.IsPrimitive || type.IsGenericInstance) return false;
            var found = Resolve(type);
            return found != null && !found.IsEnum && Own(found) && found.Fields.Any(f => !f.IsStatic && HoldsCoded(f.FieldType, depth + 1));
        }

        // Whether a struct is laid out by its fields, each found by its name in the game's struct: the game's own, and
        // the API's that hold more than numbers (Navigation.NavMesh, Geometry.Mesh), whose fields are the game's by
        // name. Not Unity's or Unity.Mathematics', whose values are shown where they hold numbers alone (Laid) and not
        // at all otherwise: their fields are Unity's own names.
        static bool Own(TypeDefinition type)
        {
            var from = type.Module.Assembly.Name.Name;
            return from != "Unity.Mathematics" && !from.StartsWith("UnityEngine", StringComparison.Ordinal);
        }

        // ...and a generic one of the game's own, its fields with what it is of (Slot<int>). Not .NET's (int?, a tuple)
        static bool OwnGeneric(TypeReference type)
        {
            if (!(type is GenericInstanceType generic) || !generic.IsValueType) return false;
            var from = generic.ElementType.Scope?.Name ?? "";
            return !(generic.ElementType.Namespace ?? "").StartsWith("System", StringComparison.Ordinal) && from != ApiAssembly && !from.StartsWith("Unity.", StringComparison.Ordinal)
                && !from.StartsWith("UnityEngine", StringComparison.Ordinal);
        }

        // A field of a simulated class as plain code names it: this assembly's, or another assembly's [Local] one,
        // found the first time it is written here. Null for what is no field of the simulation's.
        State StateOf(FieldReference reference)
        {
            var type = Resolve(reference.DeclaringType);
            var field = type?.Fields.FirstOrDefault(f => f.Name == reference.Name && !f.IsStatic);
            if (field == null) return null;
            if (states.TryGetValue(field, out var state) || type.Module == module) return state;
            var lowered = elsewhere?.Lowered(type.FullName.Replace('/', '+'), field.Name);
            // (A body only plain code uses is Unity's own component to it, which no facts call a [Local] field)
            if (Local(type, field) && (IsBody(field.FieldType) ? lowered != null : !UnityObject(field.FieldType) || IsReference(field.FieldType) || IsRow(field.FieldType)))
            {
                state = new State { Field = field, Name = Named(field), Local = true, Bit = LocalBit(field) };
                Uses(state, lowered);
                Lay(state);
            }
            states[field] = state;
            return state;
        }

        static bool Marked(ICustomAttributeProvider on, string attribute, string space = Space)
        {
            if (!on.HasCustomAttributes) return false;
            foreach (var a in on.CustomAttributes)
            {
                if (a.AttributeType.Name == attribute && a.AttributeType.Namespace == space) return true;
            }
            return false;
        }

        // An AnimationCurve or a Gradient, or an array or a list of them: keys the Inspector set, the same in the match;
        // and a PhysicsMaterial2D, the asset it names (the lowering's Unity.Physics2D.Materials)
        static bool Unchanged(TypeReference type)
        {
            if (type is ArrayType array) return Unchanged(array.ElementType);
            if (type is GenericInstanceType generic) return generic.ElementType.FullName == ListName && generic.GenericArguments.Count == 1 && Unchanged(generic.GenericArguments[0]);
            return type.FullName == "UnityEngine.AnimationCurve" || type.FullName == "UnityEngine.Gradient" || type.FullName == "UnityEngine.PhysicsMaterial2D";
        }

        bool UnityObject(TypeReference type)
        {
            if (type.IsValueType || type.IsGenericParameter || type.IsArray) return false;
            for (var at = Resolve(type); at != null; at = at.BaseType == null ? null : Resolve(at.BaseType))
            {
                if (at.FullName == "UnityEngine.Object") return true;
            }
            return false;
        }

        // Whether a type is a simulated class (of this assembly or another, abstract or not, under another or not), or
        // an interface the game's code reaches simulated classes through, which a value of is an entity as one of a
        // class is: what the facts name (Interfaces), with nothing said of one where there are none
        bool IsIdentity(TypeReference type)
        {
            if (type == null) return false;
            // Asked of the class of nearly every line's field and call: by the reference first, of which each class has few
            if (!identityByReference.TryGetValue(type, out var known)) identityByReference[type] = known = IdentityByName(type);
            return known;
        }

        // ...or SimulatedIdentity itself: a value of either is an entity, shown as an object of any class that shows it
        bool IsReference(TypeReference type) => type != null && (type.FullName == Base || IsIdentity(type));

        bool IdentityByName(TypeReference type)
        {
            if (type.IsGenericParameter || type.IsArray || type.IsByReference || type.IsGenericInstance || type.IsValueType) return false;
            if (identityByName.TryGetValue(type.FullName, out var known)) return known;
            var found = Resolve(type);
            known = found != null && !found.HasGenericParameters && (found.IsInterface ? Through(found) : found.IsClass && Simulated(found));
            identityByName[type.FullName] = known;
            return known;
        }

        // Whether a type is one of the package's components a field of a simulated class holds as the entity of the object
        // it is on (the lowering's IsKeptBody): plain C# is handed the component on the object showing that entity
        static bool IsBody(TypeReference type) =>
            type != null && !type.IsArray && !type.IsByReference
            && (type.Namespace == Space
                ? type.Name == "PurrRigidbody" || type.Name == "PurrRigidbody2D" || type.Name == "PurrWheelCollider" || type.Name == "PurrCar" || type.Name == "PurrAnimator" || type.Name == "PurrNavMeshAgent" || type.Name == "PurrCharacterController" || type.Name == "PurrCharacterController2D"
                : type.Namespace == "UnityEngine" && type.Name == "CharacterController" || IsUnitys(type.FullName));

        // ...and those that are Unity's own, which show what the match has of them
        static bool IsUnitys(string type) => type == ObstacleType || type == LinkType || type == OldLinkType || type == TilemapType || type == GridType;

        // IdentityWeave's that finds the object of type `of` a reference names, and its that writes which entity one is
        MethodReference Referring(TypeReference of) => Generic(IsBody(of) ? "ReferBody" : IsThrough(of) ? "ReferThrough" : "Refer", 3, of);

        void Naming(ILProcessor il, TypeReference of)
        {
            // An interface's value is one of the simulated classes that implement it
            if (IsThrough(of)) il.Emit(OpCodes.Castclass, module.ImportReference(api.GetType(Base)));
            il.Emit(OpCodes.Call, Api(IsBody(of) ? "NameBody" : "Name", 3));
        }

        // Whether a type is an interface of the game's simulated classes, which a value of is an entity
        bool IsThrough(TypeReference type) => IsIdentity(type) && Resolve(type)?.IsInterface == true;

        bool Through(TypeDefinition face)
        {
            var named = elsewhere?.Interfaces;
            return named != null && named.Contains(LoweredName(face));
        }

        // A type as the lowering names it: its namespace's and its own
        static string LoweredName(TypeDefinition type) =>
            string.IsNullOrEmpty(Outermost(type).Namespace) ? type.Name : Outermost(type).Namespace + "." + type.Name;

        // Whether a class is SimulatedIdentity's, directly or under another class that is (a Harvester under a Unit)
        bool Simulated(TypeDefinition type)
        {
            // Asked of the class of every call in the assembly, and each class's answer is one
            if (type == null) return false;
            if (!simulatedTypes.TryGetValue(type, out var known)) simulatedTypes[type] = known = UnderBase(type);
            return known;
        }

        bool UnderBase(TypeDefinition type)
        {
            for (var depth = 0; type != null && depth < 64; depth++)
            {
                var above = type.BaseType;
                if (above == null) return false;
                if (above.FullName == Base) return true;
                if (above.FullName == "UnityEngine.MonoBehaviour" || above.FullName == "System.Object") return false;
                type = Resolve(above);
            }
            return false;
        }

        // Whether a type is a ScriptableObject class of the game's, whose assets the build bakes as the rows of its
        // data type: a field of it holds its row's number, and plain C# is handed the asset (the lowering's rule,
        // Lowerer.ScriptableObjects.cs: a class of the game's own deriving from Unity's ScriptableObject). Or a tile, of
        // the game's or not (Lowerer.Unity.Tilemaps.cs)
        bool IsRow(TypeReference type)
        {
            if (type == null || type.IsGenericParameter || type.IsArray || type.IsByReference || type.IsGenericInstance || type.IsValueType) return false;
            if (rowByName.TryGetValue(type.FullName, out var known)) return known;
            var found = Resolve(type);
            known = false;
            for (var at = found; at != null && !known; at = at.BaseType == null ? null : Resolve(at.BaseType)) known = at.FullName == TileType;
            if (!known && found != null && found.IsClass && !found.HasGenericParameters && Own(found))
            {
                for (var at = found.BaseType == null ? null : Resolve(found.BaseType); at != null; at = at.BaseType == null ? null : Resolve(at.BaseType))
                {
                    if (at.FullName != "UnityEngine.ScriptableObject") continue;
                    known = true;
                    break;
                }
            }
            rowByName[type.FullName] = known;
            return known;
        }

        TypeDefinition Resolve(TypeReference type)
        {
            try
            {
                return type.Resolve();
            }
            catch (AssemblyResolutionException)
            {
                return null;
            }
        }

        AssemblyDefinition Resolve(AssemblyNameReference name)
        {
            try
            {
                return module.AssemblyResolver.Resolve(name);
            }
            catch (AssemblyResolutionException)
            {
                return null;
            }
        }

        // How a C# value of `type` is laid out against the packet's: its bytes as they are (a number, a bool, and a
        // struct of Unity's, of Unity.Mathematics' or of the API's that holds numbers alone: a vector, an Entity), a
        // whole number of the schema's own width (an enum), or text. AsNone for what plain C# isn't shown yet.
        int Laid(TypeReference type, out int size, out MetadataType whole)
        {
            whole = MetadataType.Int32;
            size = Number(type.MetadataType);
            if (size > 0) return AsBytes;
            if (type.MetadataType == MetadataType.String) return AsText;
            // A character: two bytes in C#, a whole code point of four in the packet (IdentityWeave.Character)
            if (type.MetadataType == MetadataType.Char) return AsLetter;
            // A player: PurrNet's PlayerID in C#, its place in the match in the packet (IdentityWeave.Player, PlaceOf)
            if (type.Namespace == "PurrNet" && type.Name == "PlayerID" && !type.IsNested)
            {
                size = 0;
                return AsPlayer;
            }
            if (!type.IsValueType || type.IsGenericInstance || type.IsGenericParameter) return AsNone;
            var found = Resolve(type);
            if (found == null) return AsNone;
            if (found.IsEnum)
            {
                var value = found.Fields.FirstOrDefault(f => !f.IsStatic);
                if (value == null) return AsNone;
                whole = value.FieldType.MetadataType;
                size = Number(whole);
                return size > 0 && whole != MetadataType.Single && whole != MetadataType.Double && whole != MetadataType.Boolean ? AsWhole : AsNone;
            }
            var from = found.Module.Assembly.Name.Name;
            if (from != ApiAssembly && from != "Unity.Mathematics" && !from.StartsWith("UnityEngine", StringComparison.Ordinal)) return AsNone;
            if (!Numbers(found, 0)) return AsNone;
            size = -1;
            return AsBytes;
        }

        static int Number(MetadataType type)
        {
            switch (type)
            {
            case MetadataType.Boolean:
            case MetadataType.SByte:
            case MetadataType.Byte:
                return 1;
            case MetadataType.Int16:
            case MetadataType.UInt16:
                return 2;
            case MetadataType.Int32:
            case MetadataType.UInt32:
            case MetadataType.Single:
                return 4;
            case MetadataType.Int64:
            case MetadataType.UInt64:
            case MetadataType.Double:
                return 8;
            default:
                return 0;
            }
        }

        // Whether a struct holds numbers alone, however deep
        bool Numbers(TypeDefinition type, int depth)
        {
            if (depth > 8 || type.HasGenericParameters) return false;
            var any = false;
            foreach (var field in type.Fields)
            {
                if (field.IsStatic) continue;
                any = true;
                if (Number(field.FieldType.MetadataType) > 0) continue;
                if (!field.FieldType.IsValueType || field.FieldType.IsGenericInstance) return false;
                var inner = Resolve(field.FieldType);
                if (inner == null || inner.IsEnum || !Numbers(inner, depth + 1)) return false;
            }
            return any;
        }

        // ---- The code that is plain C# ----

        // A helper method on a simulated class reached only from lowered (simulated) methods, never from plain C#,
        // runs in the simulation, not as plain C#, so scanning it as plain C# would emit false-positive warnings.
        void LoweredHelpers()
        {
            if (lowered.Count == 0) return;
            var simCalled = new HashSet<MethodDefinition>();
            var plainCalled = new HashSet<MethodDefinition>();
            var allMethods = new List<MethodDefinition>();
            void CollectTypes(TypeDefinition t)
            {
                foreach (var m in t.Methods)
                    if (m.HasBody) allMethods.Add(m);
                foreach (var n in t.NestedTypes)
                    CollectTypes(n);
            }
            foreach (var t in module.Types) CollectTypes(t);

            // A coroutine's or an async method's steps are what the compiler made of it (`<Run>d__3.MoveNext`): they
            // run for the method that starts them, simulated or plain, and are no way in of their own
            var steps = new Dictionary<TypeDefinition, MethodDefinition>();
            foreach (var m in allMethods)
                if (StepsOf(m) is TypeDefinition machine && machine.DeclaringType == m.DeclaringType)
                    steps[machine] = m;

            // Seed: methods directly called by lowered methods vs methods directly called by plain-C# entry points.
            bool IsPlainRoot(MethodDefinition m)
            {
                if (lowered.Contains(m) || OfLowered(m) || steps.ContainsKey(m.DeclaringType)) return false;
                var t = m.DeclaringType;
                if (t == null || !t.IsClass || !Simulated(t)) return true;
                if (m.IsConstructor || m.IsGetter || m.IsSetter || m.Name == "Reset" || m.Name == "OnValidate") return false;
                if (Marked(m, "ViewAttribute") || (Marked(m, "OnAttribute`1") && Marked(m, "LocalAttribute")) || Marked(m, "LocalAttribute")) return true;
                // A [ViewCall] is this machine's plain C#, though the simulation's code names it at each call: the
                // lowering made the call an event, and the generated part is what runs the method
                if (Marked(m, "ViewCallAttribute")) return true;
                // A View's lines and a raise kept true, as the generated part runs them (`Purr__Once<n>`, `Purr__Kept<n>`):
                // what they call is this machine's plain C#, though the simulated method's own lambda names it too
                if (m.Name.StartsWith(OncePrefix, StringComparison.Ordinal) || m.Name.StartsWith(KeptPrefix, StringComparison.Ordinal)) return true;
                return m.Name == "Awake" || m.Name == "Start" || m.Name == "Update" || m.Name == "LateUpdate" || m.Name == "FixedUpdate"
                    || m.Name == "OnEnable" || m.Name == "OnDisable" || m.Name == "OnDestroy" || m.Name == "OnGUI";
            }

            // Whether a call may be of a simulated class's method in this assembly. Nearly every call of a game's code is
            // of neither, and finding a method through its references is what costs: its class says so without
            bool MayBeHere(MethodReference called, bool allowNested)
            {
                var on = called.DeclaringType;
                if (on == null || on.Scope is AssemblyNameReference) return false;
                return allowNested || !(on.GetElementType() is TypeDefinition type) || Simulated(type);
            }

            void Walk(MethodDefinition root, HashSet<MethodDefinition> into, bool allowNested = false)
            {
                var stack = new Stack<MethodDefinition>();
                stack.Push(root);
                while (stack.Count > 0)
                {
                    var cur = stack.Pop();
                    if (!cur.HasBody) continue;
                    // ...a coroutine's or an async method's steps, where they are
                    if (StepsOf(cur) is TypeDefinition machine)
                        foreach (var step in machine.Methods)
                            if (step.HasBody && into.Add(step)) stack.Push(step);
                    foreach (var ins in cur.Body.Instructions)
                    {
                        if ((ins.OpCode.Code == Code.Call || ins.OpCode.Code == Code.Callvirt || ins.OpCode.Code == Code.Ldftn)
                            && ins.Operand is MethodReference mr && MayBeHere(mr, allowNested))
                        {
                            var def = mr.Resolve();
                            if (def == null || def.Module != module || lowered.Contains(def)) continue;
                            bool onSim = def.DeclaringType != null && def.DeclaringType.IsClass && Simulated(def.DeclaringType);
                            bool onSimClosure = allowNested && def.DeclaringType != null && def.DeclaringType.IsNested
                                && def.DeclaringType.DeclaringType != null && Simulated(def.DeclaringType.DeclaringType);
                            if ((onSim || onSimClosure) && into.Add(def))
                                stack.Push(def);
                        }
                    }
                }
            }

            foreach (var m in lowered.ToList()) Walk(m, simCalled);
            // A [ShouldPredict] method is the simulation's to call, and plain C# may call it too, as it may a helper
            foreach (var m in allMethods)
                if (Marked(m, "ShouldPredictAttribute") && simCalled.Add(m)) Walk(m, simCalled);
            // BehaviorTree<T> static field initializers live in .cctor and reference leaf
            // lambdas in compiler-generated <>c closures.
            foreach (var m in allMethods)
            {
                if (m.Name == ".cctor" && m.DeclaringType != null && Simulated(m.DeclaringType)
                    && m.DeclaringType.Fields.Any(f => f.IsStatic && f.FieldType.Name.StartsWith("BehaviorTree`", StringComparison.Ordinal)))
                    Walk(m, simCalled, allowNested: true);
            }
            foreach (var m in allMethods)
                if (IsPlainRoot(m)) Walk(m, plainCalled);
            // What only the editor's Reset and OnValidate call runs with no match, as they do
            foreach (var m in allMethods)
                if ((m.Name == "Reset" || m.Name == "OnValidate") && !m.IsStatic && Simulated(m.DeclaringType)) Walk(m, simCalled);

            foreach (var m in simCalled)
                if (!plainCalled.Contains(m) && !IsPlainRoot(m) && m.DeclaringType != null && Simulated(m.DeclaringType))
                    lowered.Add(m);
            FindMatchOnly(allMethods, steps, IsPlainRoot);
        }

        // The class the compiler made of a coroutine or an async method (`<Run>d__3`), from the attribute it marks the
        // method with (AsyncStateMachine, IteratorStateMachine, AsyncIteratorStateMachine); null for any other method
        static TypeDefinition StepsOf(MethodDefinition method)
        {
            if (!method.HasCustomAttributes) return null;
            foreach (var attribute in method.CustomAttributes)
            {
                var name = attribute.AttributeType;
                if (name.Namespace != "System.Runtime.CompilerServices" || !name.Name.EndsWith("StateMachineAttribute", StringComparison.Ordinal)) continue;
                if (attribute.ConstructorArguments.Count == 1 && attribute.ConstructorArguments[0].Value is TypeReference machine)
                    return machine.Resolve();
            }
            return null;
        }

        // Whether Unity runs a method as C#: one the simulation doesn't call. Of a simulated class, not what the
        // compiler wrote of it (its constructor, its properties' accessors) nor the editor's own Reset and OnValidate,
        // which run with no match: none of those reads a frame's values.
        bool Plain(MethodDefinition method)
        {
            if (lowered.Contains(method) || OfLowered(method)) return false;
            var type = method.DeclaringType;
            if (type.IsClass && Simulated(type))
                return !method.IsConstructor && !method.IsGetter && !method.IsSetter && method.Name != "Reset" && method.Name != "OnValidate"
                       && !method.Name.StartsWith(CommandPrefix, StringComparison.Ordinal);
            // What the compiler made of a method the simulation calls (an async method's steps): `<Name>d__N`
            var outer = type.DeclaringType;
            if (outer != null && type.Name.Length > 1 && type.Name[0] == '<')
            {
                var end = type.Name.IndexOf('>');
                var of = end > 1 ? type.Name.Substring(1, end - 1) : null;
                var named = of == null ? null : outer.Methods.Where(m => m.Name == of).ToList();
                if (named != null && named.Count > 0 && named.All(lowered.Contains)) return false;
            }
            return true;
        }

        // What the compiler made of a lambda or a local function in a method the simulation runs: `<Pulse>b__7_0` on
        // the class (a View's lambda that reads the class's fields, `View(() => Dial.Tally(pulses, made))`),
        // `<Pour>b__0` on a class it nested there for what the lambda captures, `<Fire>g__Aim|3_0` for a local
        // function. The simulation runs the method as the lowering wrote it, and the generated part plays a View's
        // statements itself, so none of it runs as C#: no reason for the frame to go through the class. One of a
        // method that is plain C# (a [View]'s, an Update's) is plain as that method is
        bool OfLowered(MethodDefinition method)
        {
            var name = method.Name;
            var end = name.IndexOf('>');
            if (name.Length < 2 || name[0] != '<' || end < 2 || end + 3 >= name.Length) return false;
            if ((name[end + 1] != 'b' && name[end + 1] != 'g') || name[end + 2] != '_' || name[end + 3] != '_') return false;
            var of = name.Substring(1, end - 1);
            for (var type = method.DeclaringType; type != null; type = type.DeclaringType)
            {
                var named = type.Methods.Where(m => m.Name == of).ToList();
                if (named.Count > 0) return named.All(lowered.Contains);
            }
            return false;
        }

        // What a method that runs as C# reads, asks and writes of simulated classes
        void Scan(MethodDefinition method)
        {
            List<KeyValuePair<Instruction, State>> wrote = null;
            List<(Instruction make, string field)> selectors = null;
            foreach (var instruction in method.Body.Instructions)
            {
                var code = instruction.OpCode.Code;
                StaticRead(method, instruction); // A static the simulation keeps, read (IdentityWeaver.Statics.cs)
                if ((code == Code.Ldfld || code == Code.Ldflda) && instruction.Operand is FieldReference field)
                {
                    if (!IsIdentity(field.DeclaringType)) continue;
                    if (code == Code.Ldfld && KeepsOwn(field))
                    {
                        // `rb`, which the simulation's code alone gives the object's own: Own<T>(object) gives it
                        instruction.OpCode = OpCodes.Call;
                        instruction.Operand = Generic("Own", 1, module.ImportReference(field.FieldType));
                        changed = true;
                        continue;
                    }
                    Reads(method, instruction, field.DeclaringType, field.Name);
                    // Its address taken for more than a look at it: something may be written through it
                    if (code == Code.Ldflda && !Looks(instruction) && Sends(method, instruction, field, out var state))
                        (wrote ??= new List<KeyValuePair<Instruction, State>>()).Add(new KeyValuePair<Instruction, State>(instruction, state));
                }
                else if (code == Code.Stfld && instruction.Operand is FieldReference stored)
                {
                    if (IsIdentity(stored.DeclaringType) && Sends(method, instruction, stored, out var state))
                        (wrote ??= new List<KeyValuePair<Instruction, State>>()).Add(new KeyValuePair<Instruction, State>(instruction, state));
                }
                else if ((code == Code.Call || code == Code.Callvirt) && instruction.Operand is MethodReference called)
                {
                    if (called.Name == "get_occupied" && IsLink(called.DeclaringType) && module.Assembly.Name.Name != ApiAssembly) // (whose own asks Unity's)
                    {
                        // `link.occupied`, which Unity says of its own agents: the match's are asked
                        instruction.OpCode = OpCodes.Call;
                        instruction.Operand = Api("Occupied", 1);
                        changed = true;
                    }
                    else if (called.HasThis && called.Parameters.Count == 0 && called.Name.StartsWith("get_", StringComparison.Ordinal) && IsIdentity(called.DeclaringType))
                        Reads(method, instruction, called.DeclaringType, "<" + called.Name.Substring(4) + ">k__BackingField");
                    else
                    {
                        if (called.Name == "CopyTo" && called.DeclaringType is GenericInstanceType rows &&
                            rows.ElementType.FullName == Space + ".Found`1" && rows.ElementType.Scope.Name == ApiAssembly &&
                            FieldSelector(instruction, out var make, out var fieldName))
                            (selectors ??= new List<(Instruction, string)>()).Add((make, fieldName));
                        Asks(method, instruction, called);
                        SubscribedEvent(called);
                    }
                }
            }
            if (selectors == null && wrote == null) return;
            if (selectors != null)
            {
                var register = module.ImportReference(api.GetType(Space + ".FoundFields").Methods.Single(m => m.Name == "Register"));
                var il = method.Body.GetILProcessor();
                foreach (var (make, field) in selectors)
                {
                    var next = make.Next;
                    il.InsertBefore(next, il.Create(OpCodes.Dup));
                    il.InsertBefore(next, il.Create(OpCodes.Ldstr, field));
                    il.InsertBefore(next, il.Create(OpCodes.Call, register));
                }
            }
            if (wrote != null) foreach (var write in wrote) Mark(method, write.Key, write.Value);
            Long(method.Body);
            changed = true;
        }

        // Roslyn caches a noncapturing lambda (newobj, dup, stsfld). Record it once where it is
        // constructed. A conversion, property, method call or other computation keeps its ordinary loop.
        static bool FieldSelector(Instruction call, out Instruction make, out string name)
        {
            name = null;
            make = call.Previous;
            if (make?.OpCode.Code != Code.Stsfld || make.Previous?.OpCode.Code != Code.Dup) return false;
            make = make.Previous.Previous;
            if (make?.OpCode.Code != Code.Newobj || make.Previous?.OpCode.Code != Code.Ldftn ||
                !(make.Previous.Operand is MethodDefinition lambda) || !lambda.HasBody || lambda.IsStatic ||
                lambda.Parameters.Count != 1 || !lambda.Name.StartsWith("<", StringComparison.Ordinal)) return false;
            var body = lambda.Body.Instructions;
            if (body.Count != 3 || body[0].OpCode.Code != Code.Ldarg_1 || body[1].OpCode.Code != Code.Ldfld ||
                body[2].OpCode.Code != Code.Ret || !(body[1].Operand is FieldReference field) ||
                field.DeclaringType.FullName != lambda.Parameters[0].ParameterType.FullName ||
                field.FieldType.FullName != lambda.ReturnType.FullName) return false;
            name = field.Name;
            return true;
        }

        // Whether a field's address is taken only to read it: a field of the struct it holds loaded, or one of the
        // struct's properties or its text asked
        static bool Looks(Instruction address)
        {
            var next = address.Next;
            while (next != null && next.OpCode.Code == Code.Ldflda) next = next.Next;
            if (next != null && next.OpCode.Code == Code.Constrained) next = next.Next;
            if (next == null) return false;
            if (next.OpCode.Code == Code.Ldfld || next.OpCode.Code == Code.Ldobj) return true;
            return (next.OpCode.Code == Code.Call || next.OpCode.Code == Code.Callvirt) && next.Operand is MethodReference called && called.HasThis && called.Parameters.Count == 0
                   && (called.Name.StartsWith("get_", StringComparison.Ordinal) || called.Name == "ToString" || called.Name == "GetHashCode");
        }

        // Whether a write of `field` in plain code is one the simulation is sent: a [Local] field of a simulated
        // class that the simulation's own code reads. One it reads whose value a write can't pass yet is said, once,
        // and so is one it only writes (Lost).
        bool Sends(MethodDefinition method, Instruction at, FieldReference field, out State state)
        {
            state = StateOf(field);
            if (state == null || !state.Local) return false;
            if (!state.Wanted)
            {
                if (state.Stored) Lost(method, at, field, state);
                return false;
            }
            if (at.Previous != null && at.Previous.OpCode.OpCodeType == OpCodeType.Prefix) return false;
            if (state.Sent)
            {
                if (writtenSeen.Add(field.DeclaringType.FullName)) written.Add(field.DeclaringType);
                return true;
            }
            if (state.WarnedWrite) return false;
            state.WarnedWrite = true;
            var why = state.Bit >= 64 ? "only a class's first 64 [Local] fields do. Remove [Local] fields or split the class"
                : $"{(state.Leaves.Count == 0 ? state.Lacks : state.Leaves.FirstOrDefault(l => IsCoded(l.Type)) is Leaf coded ? coded.Type.Name + " values" : "lists")} can't be passed yet. Use numbers, bools, enums, characters, text, vectors, Entity, simulated class references or structs of them";
            Say(Codes.Unsent, false, method, at, $"{field.DeclaringType.Name}.{state.Name} is set here in plain C#, but the value doesn't reach simulated code: {why}");
            return false;
        }

        // A [Local] field the simulation's own code writes and never reads, written in plain C#: what is written is
        // sent nowhere, and the simulation's value is stored over it. Said once a
        // field, at the first write a person wrote: an auto-property's setter is the compiler's, and its callers aren't
        // looked for
        void Lost(MethodDefinition method, Instruction at, FieldReference field, State state)
        {
            if (state.WarnedWrite || method.IsSetter && Marked(method, "CompilerGeneratedAttribute", "System.Runtime.CompilerServices")) return;
            state.WarnedWrite = true;
            Say(Codes.Overwritten, false, method, at, $"{field.DeclaringType.Name}.{state.Name} is set here in plain C#, but view code overwrites it and never reads it. "
                + "To change the match, call a [Command]. To tell a view something, set a [Local] field the view reads");
        }

        // The write at `at` (a field stored, or its address taken) followed by IdentityWeave.Wrote(object, bit). The
        // instruction itself stays the first of what replaces it, so what jumps to it still does.
        void Mark(MethodDefinition method, Instruction at, State state)
        {
            var body = method.Body;
            var il = body.GetILProcessor();
            var field = (FieldReference)at.Operand;
            var wrote = Api("Wrote", 2);
            Instruction last;
            if (at.OpCode.Code == Code.Stfld)
            {
                // object, value -> value kept aside; object, object, value stored; object, bit said
                var value = Variable(body, module.ImportReference(field.FieldType));
                at.OpCode = OpCodes.Stloc;
                at.Operand = value;
                il.InsertAfter(at, last = Instruction.Create(OpCodes.Dup));
                il.InsertAfter(last, last = Instruction.Create(OpCodes.Ldloc, value));
                il.InsertAfter(last, last = Instruction.Create(OpCodes.Stfld, field));
                il.InsertAfter(last, last = Instruction.Create(OpCodes.Ldc_I4, state.Bit));
                il.InsertAfter(last, Instruction.Create(OpCodes.Call, wrote));
            }
            else
            {
                // object -> object, object, bit said; the object's field's address
                at.OpCode = OpCodes.Dup;
                at.Operand = null;
                il.InsertAfter(at, last = Instruction.Create(OpCodes.Ldc_I4, state.Bit));
                il.InsertAfter(last, last = Instruction.Create(OpCodes.Call, wrote));
                il.InsertAfter(last, Instruction.Create(OpCodes.Ldflda, field));
            }
        }

        // A method that grew may have a jump too far for its short form: each is written in the long one
        static void Long(MethodBody body)
        {
            foreach (var instruction in body.Instructions)
            {
                switch (instruction.OpCode.Code)
                {
                case Code.Br_S: instruction.OpCode = OpCodes.Br; break;
                case Code.Brfalse_S: instruction.OpCode = OpCodes.Brfalse; break;
                case Code.Brtrue_S: instruction.OpCode = OpCodes.Brtrue; break;
                case Code.Beq_S: instruction.OpCode = OpCodes.Beq; break;
                case Code.Bge_S: instruction.OpCode = OpCodes.Bge; break;
                case Code.Bgt_S: instruction.OpCode = OpCodes.Bgt; break;
                case Code.Ble_S: instruction.OpCode = OpCodes.Ble; break;
                case Code.Blt_S: instruction.OpCode = OpCodes.Blt; break;
                case Code.Bne_Un_S: instruction.OpCode = OpCodes.Bne_Un; break;
                case Code.Bge_Un_S: instruction.OpCode = OpCodes.Bge_Un; break;
                case Code.Bgt_Un_S: instruction.OpCode = OpCodes.Bgt_Un; break;
                case Code.Ble_Un_S: instruction.OpCode = OpCodes.Ble_Un; break;
                case Code.Blt_Un_S: instruction.OpCode = OpCodes.Blt_Un; break;
                case Code.Leave_S: instruction.OpCode = OpCodes.Leave; break;
                }
            }
        }

        // Whether a simulated class, of this assembly or another, keeps its object's own body in a field (IdentityFacts.Field.Own)
        bool KeepsOwn(FieldReference field)
        {
            var type = Resolve(field.DeclaringType);
            if (type == null || type.IsInterface) return false;
            var metadata = type.FullName.Replace('/', '+');
            IdentityFacts.Identity known = null;
            if (type.Module == module) facts?.ByClass.TryGetValue(metadata, out known);
            else known = elsewhere?.Of(metadata);
            return known != null && known.Fields.Any(f => f.Own && f.Key == field.Name);
        }

        // Plain code reads a simulated class's field: this assembly's is stored each frame from here on; another's is
        // said to the runtime as this assembly loads, by the field's name in its component
        void Reads(MethodDefinition method, Instruction at, TypeReference declaring, string fieldName)
        {
            var type = Resolve(declaring);
            if (type == null) return;
            if (type.IsInterface)
            {
                // A property read through an interface (`target.Health` of an IDamageable): each class that implements
                // it, of whichever assembly, has its own `Health` stored, which the runtime finds by the interface
                // (IdentityClass.Through). A property that is a reference to an entity's class has that class followed.
                var name = Named(new FieldReference(fieldName, module.TypeSystem.Object, declaring));
                if (!readElsewhereSeen.Add(declaring.FullName + "::" + name)) return;
                readElsewhere.Add(new KeyValuePair<TypeReference, string>(declaring, name));
                var property = type.Properties.FirstOrDefault(p => p.Name == name && p.GetMethod != null && !p.GetMethod.HasParameters);
                if (property != null && IsReference(property.PropertyType) && askedSeen.Add(property.PropertyType.FullName)) asked.Add(module.ImportReference(property.PropertyType));
                return;
            }
            if (type.Module != module)
            {
                // What is no value of the match's is plain C#'s own to read, as in its own assembly (Found): a field
                // the facts don't keep (an Image, an Animator, a UnityEvent the Inspector set), or with none, one of
                // Unity's objects; and an AnimationCurve, a Gradient or a PhysicsMaterial2D, which the match never changes
                var theirs = type.Fields.FirstOrDefault(f => f.Name == fieldName && !f.IsStatic);
                var known = elsewhere?.Of(type.FullName.Replace('/', '+'));
                var fact = known?.Fields.FirstOrDefault(f => f.Key == fieldName);
                if (theirs != null && (Unchanged(theirs.FieldType) || (known != null
                    ? fact == null || (fact.Kind != "state" && fact.Kind != "local")
                    : UnityObject(theirs.FieldType) && !IsReference(theirs.FieldType) && !IsRow(theirs.FieldType)))) return;
                var name = Named(new FieldReference(fieldName, module.TypeSystem.Object, declaring));
                if (!readElsewhereSeen.Add(declaring.FullName + "::" + name)) return;
                readElsewhere.Add(new KeyValuePair<TypeReference, string>(declaring, name));
                // What it refers to other entities by, as its own assembly's fill hands them over
                if (theirs == null) return;
                var read = new State { Field = theirs, Name = name, Stored = true };
                if (Local(type, theirs)) Uses(read, elsewhere?.Lowered(type.FullName.Replace('/', '+'), theirs.Name));
                if (!read.Stored) return;
                if (fact != null && fact.Tag) read.Lacks = "the text of tag fields";
                else Lay(read);
                Refers(read);
                // ...and what it can't be shown, said as at its own assembly's reading
                if (read.Leaves.Count == 0 && read.Lacks != null)
                    Say(Codes.Unread, false, method, at, $"{type.Name}.{name} is read here in plain C#, which can't see the match's {read.Lacks} yet and only gets the starting value. Keep what plain C# needs in a field of a supported type: {ShownKinds}");
                return;
            }
            var field = type.Fields.FirstOrDefault(f => f.Name == fieldName);
            if (field == null || !states.TryGetValue(field, out var state) || state == null) return;
            // A [Local] field nothing the simulation runs writes is plain C#'s own value: no frame stores over it
            if (!state.Stored) return;
            if (state.Leaves.Count > 0)
            {
                if (!state.Read) Refers(state);
                state.Read = true;
                return;
            }
            if (state.Warned) return;
            state.Warned = true;
            Say(Codes.Unread, false, method, at, $"{type.Name}.{state.Name} is read here in plain C#, which can't see the match's {state.Lacks} yet and only gets the starting value. Keep what plain C# needs in a field of a supported type: {ShownKinds}");
        }

        // The classes a field refers to other entities by (itself, a list's elements, a struct's fields): plain code
        // that reads the field is handed those classes' objects, and none for an entity that hasn't the component,
        // so the runtime follows each from here on, as it does one GetComponent asks for
        void Refers(State state)
        {
            foreach (var leaf in state.Leaves)
            {
                if (leaf.Kind == AsCollection) RefersWithin(leaf.Type);
                if (leaf.Kind != AsReference || IsBody(leaf.Type)) continue;
                var named = module.ImportReference(leaf.Type);
                if (askedSeen.Add(named.FullName)) asked.Add(named);
            }
        }

        // ...and those a value plain code is handed whole refers to (an event an [On<T>, Local] hears, a component read by
        // its Entity, an object of the game's), however deep: each is the object showing the entity (PurrReferences)
        void RefersWithin(TypeReference type, int depth = 0)
        {
            if (type is GenericInstanceType generic)
            {
                foreach (var of in generic.GenericArguments) RefersWithin(of, depth + 1);
                return;
            }
            if (type is ArrayType array)
            {
                RefersWithin(array.ElementType, depth + 1);
                return;
            }
            if (IsReference(type))
            {
                var named = module.ImportReference(type);
                if (askedSeen.Add(named.FullName)) asked.Add(named);
                return;
            }
            if (depth > 8 || type.IsPrimitive || type.IsGenericParameter) return;
            var found = Resolve(type);
            if (found == null || found.IsEnum || !Own(found)) return;
            if (!type.IsValueType)
            {
                // An object is of any class of its family, each with its own fields
                if (!IsObject(found)) return;
                Preserve(found);
                foreach (var one in Family(found))
                {
                    if (!referred.Add(one)) continue;
                    foreach (var field in one.Fields)
                        if (!field.IsStatic) RefersWithin(field.FieldType);
                    if (one.BaseType != null) RefersWithin(one.BaseType);
                }
                return;
            }
            foreach (var field in found.Fields)
                if (!field.IsStatic) RefersWithin(field.FieldType, depth + 1);
        }

        readonly HashSet<TypeDefinition> referred = new HashSet<TypeDefinition>();

        // GetComponent<T>() and TryGetComponent<T>(out T) of a simulated class T, on a component or a GameObject:
        // answered for the entity (IdentityWeave.Get, TryGet), and T is one the runtime follows from here on. An
        // Entity's own questions (PurrNet.Cheetah.Identities' GetComponent, TryGetComponent and HasComponent,
        // which throw as the API has them) are answered from the frame in hand: a simulated class as the one on the
        // GameObject showing the entity, and a component that is a struct as its value.
        void Asks(MethodDefinition method, Instruction at, MethodReference called)
        {
            if (!(called is GenericInstanceMethod generic) || generic.GenericArguments.Count != 1) return;
            var on = called.DeclaringType.FullName;
            var asks = generic.GenericArguments[0];
            if (at.Previous != null && at.Previous.OpCode.Code == Code.Constrained) return;
            string name;
            var follows = false;
            if (on == Space + ".Identities")
            {
                on = Space + ".Entity";
                // Of a type the method is handed (a T of its own), the answer is the caller's to weave
                if (asks.IsGenericParameter || called.Parameters.Count == 0 || called.Parameters[0].ParameterType.FullName != on) return;
                var identity = IsIdentity(asks);
                if (!identity && !asks.IsValueType) return;
                if (called.Name == "GetComponent" && called.Parameters.Count == 1) name = identity ? "Get" : "Read";
                else if (called.Name == "TryGetComponent" && called.Parameters.Count == 2) name = identity ? "TryGet" : "TryRead";
                else if (called.Name == "HasComponent" && called.Parameters.Count == 1) name = "Has";
                else return;
                follows = identity && name != "Has";
            }
            else
            {
                if (on != "UnityEngine.Component" && on != "UnityEngine.GameObject") return;
                var get = called.Name == "GetComponent" && called.Parameters.Count == 0;
                var tryGet = called.Name == "TryGetComponent" && called.Parameters.Count == 1 && called.Parameters[0].ParameterType.IsByReference;
                if (!get && !tryGet) return;
                // Plain C# calls Unity here. Only the Entity overload reads a match struct from the frame.
                if (asks.IsValueType && Resolve(asks) is TypeDefinition part && Implements(part, Space + ".IComponent"))
                {
                    Say(Codes.StructLookup, false, method, at, $"Unity's {called.Name} can't read `{asks.Name}`, a match component struct. "
                        + $"In plain C# use `entity.TryGetComponent(out {asks.Name} value)` on the simulated object's entity, or `Match.FindAll<{asks.Name}>()` for all visible rows.");
                    return;
                }
                if (!IsIdentity(asks)) return;
                name = get ? "Get" : "TryGet";
                follows = true;
            }
            // Of an interface the game's simulated classes implement: the class on the object that does (Has asks
            // the entity's classes as it is)
            if (name != "Has" && IsThrough(asks)) name += "Through";
            var takes = name.StartsWith("Try", StringComparison.Ordinal) ? 2 : 1;
            var target = weave.Methods.FirstOrDefault(m => m.Name == name && m.HasGenericParameters && m.Parameters.Count == takes && m.Parameters[0].ParameterType.FullName == on);
            if (target == null) return;
            var answered = new GenericInstanceMethod(module.ImportReference(target));
            answered.GenericArguments.Add(asks);
            at.OpCode = OpCodes.Call;
            at.Operand = answered;
            changed = true;
            if (follows && askedSeen.Add(asks.FullName)) asked.Add(asks);
            else if (!follows && asks.IsValueType && name != "Has") RefersWithin(asks);
        }

        // ---- The fills ----

        void Fills(Identity identity)
        {
            var stored = identity.States.Where(s => s.Stored && s.Leaves.Count > 0).ToList();
            identity.Shown = stored.Where(s => s.Read).Concat(stored.Where(s => !s.Read)).SelectMany(s => s.Leaves).ToList();
            identity.Read = identity.Shown.Count(l => l.Of.Read);
            identity.Sent = identity.States.Where(s => s.Sent).SelectMany(s => s.Leaves).ToList();
            // A writable list used only by plain C# has no state layout, but still belongs to this lifetime.
            var locals = identity.States.Where(s => s.Local).Select(s => s.Field).ToList();
            foreach (var field in identity.Type.Fields)
                if (!field.IsStatic && !field.IsInitOnly && field.FieldType is GenericInstanceType list &&
                    list.ElementType.FullName == ListName && Local(identity.Type, field) && !locals.Contains(field))
                    locals.Add(field);
            if (locals.Count != 0)
            {
                identity.ClearLocals = ClearLocals(identity, locals);
                changed = true;
            }
            if (identity.Sent.Count > 0)
            {
                identity.Put = Put(identity);
                changed = true;
            }
            if (identity.Shown.Count == 0) return;
            if (identity.Read > 0) identity.Fill = Fill(identity, FillName, identity.Read, false);
            identity.FillAny = Fill(identity, FillAnyName, identity.Shown.Count, true);
            changed = true;
        }

        // static void <Purr>Fill(C[] shown, IntPtr[] rows, IntPtr[] local, int count, int[] at): for each instance,
        // the first `values` of the class's shown values stored, each from at[its index] in the instance's row: the
        // match's from rows[i] and a [Local] field's from local[i], neither where that is zero. `guarded` stores
        // only those whose place isn't negative: the fill for what another assembly's code reads.
        MethodDefinition Fill(Identity identity, string name, int values, bool guarded)
        {
            var type = identity.Type;
            var fill = new MethodDefinition(name, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            fill.Parameters.Add(new ParameterDefinition("shown", ParameterAttributes.None, new ArrayType(type)));
            fill.Parameters.Add(new ParameterDefinition("rows", ParameterAttributes.None, new ArrayType(module.TypeSystem.IntPtr)));
            fill.Parameters.Add(new ParameterDefinition("local", ParameterAttributes.None, new ArrayType(module.TypeSystem.IntPtr)));
            fill.Parameters.Add(new ParameterDefinition("count", ParameterAttributes.None, module.TypeSystem.Int32));
            fill.Parameters.Add(new ParameterDefinition("at", ParameterAttributes.None, new ArrayType(module.TypeSystem.Int32)));
            var body = fill.Body;
            body.InitLocals = true;
            var i = Variable(body, module.TypeSystem.Int32);
            var row = Variable(body, module.TypeSystem.IntPtr);
            var one = Variable(body, type);
            var places = new VariableDefinition[values];
            var il = body.GetILProcessor();
            for (var f = 0; f < values; f++)
            {
                places[f] = Variable(body, module.TypeSystem.Int32);
                il.Emit(OpCodes.Ldarg, fill.Parameters[4]);
                il.Emit(OpCodes.Ldc_I4, f);
                il.Emit(OpCodes.Ldelem_I4);
                il.Emit(OpCodes.Stloc, places[f]);
            }
            var check = Instruction.Create(OpCodes.Ldloc, i);
            var loop = Instruction.Create(OpCodes.Ldarg_0);
            var next = Instruction.Create(OpCodes.Ldloc, i);
            ListLocals lists = null;
            il.Emit(OpCodes.Ldc_I4_0);
            il.Emit(OpCodes.Stloc, i);
            il.Emit(OpCodes.Br, check);
            // one = shown[i];
            il.Append(loop);
            il.Emit(OpCodes.Ldloc, i);
            il.Emit(OpCodes.Ldelem_Ref);
            il.Emit(OpCodes.Stloc, one);
            // The match's values, then this machine's: row = rows[i] (local[i]); if (row != 0) { each stored }
            for (var local = 0; local < 2; local++)
            {
                var any = false;
                for (var f = 0; f < values; f++) any |= identity.Shown[f].Of.Local == (local == 1);
                if (!any) continue;
                var none = Instruction.Create(OpCodes.Nop);
                il.Emit(local == 1 ? OpCodes.Ldarg_2 : OpCodes.Ldarg_1);
                il.Emit(OpCodes.Ldloc, i);
                il.Emit(OpCodes.Ldelem_I);
                il.Emit(OpCodes.Stloc, row);
                il.Emit(OpCodes.Ldloc, row);
                il.Emit(OpCodes.Brfalse, none);
                for (var f = 0; f < values; f++)
                {
                    var leaf = identity.Shown[f];
                    // An element's value is stored with its list's element
                    if (leaf.Of.Local != (local == 1) || leaf.In != null) continue;
                    var after = Instruction.Create(OpCodes.Nop);
                    if (guarded) None(il, places[f], leaf, after);
                    var shown = identity.Shown;
                    if (leaf.List != null) StoreList(il, lists ??= new ListLocals(body, module), leaf, one, row, places[f], sub => il.Emit(OpCodes.Ldloc, places[shown.IndexOf(sub)]));
                    else
                    {
                        Owner(il, one, leaf);
                        il.Emit(OpCodes.Ldloc, row);
                        il.Emit(OpCodes.Ldloc, places[f]);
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
                            Whole(il, one, leaf);
                            break;
                        case AsReference:
                            Current(il, one, leaf);
                            il.Emit(OpCodes.Call, Referring(leaf.Type));
                            break;
                        case AsRow:
                            il.Emit(OpCodes.Call, Generic("Row", 2, leaf.Type));
                            break;
                        case AsPlayer:
                            il.Emit(OpCodes.Call, Api("Player", 2));
                            break;
                        case AsLetter:
                            il.Emit(OpCodes.Call, Api("Character", 2));
                            break;
                        default:
                            Current(il, one, leaf);
                            il.Emit(OpCodes.Call, Api("Text", 3));
                            break;
                        }
                        il.Emit(OpCodes.Stfld, Last(leaf));
                    }
                    if (guarded) il.Append(after);
                }
                il.Append(none);
            }
            // i++; while (i < count)
            il.Append(next);
            il.Emit(OpCodes.Ldc_I4_1);
            il.Emit(OpCodes.Add);
            il.Emit(OpCodes.Stloc, i);
            il.Append(check);
            il.Emit(OpCodes.Ldarg_3);
            il.Emit(OpCodes.Blt, loop);
            il.Emit(OpCodes.Ret);
            type.Methods.Add(fill);
            return fill;
        }

        // if (place is none) goto after: -1 for a list, whose place holds its element's bytes in its top byte (which
        // may be 128 or more), and anything below zero for the others
        static void None(ILProcessor il, VariableDefinition place, Leaf leaf, Instruction after)
        {
            il.Emit(OpCodes.Ldloc, place);
            il.Emit(OpCodes.Ldc_I4_M1);
            il.Emit(leaf.List != null ? OpCodes.Beq : OpCodes.Ble, after);
        }

        // What holds a value: the object, or the struct in it the value is a field of, by its address
        void Owner(ILProcessor il, VariableDefinition one, Leaf leaf)
        {
            if (leaf.Path[0].Field.IsStatic)
            {
                StaticOwner(il, leaf); // A static's has no object (IdentityWeaver.Statics.cs)
                return;
            }
            il.Emit(OpCodes.Ldloc, one);
            for (var k = 0; k + 1 < leaf.Path.Length; k++) il.Emit(OpCodes.Ldflda, Field(leaf.Path[k]));
        }

        // ...and the value as the object has it now
        void Current(ILProcessor il, VariableDefinition one, Leaf leaf)
        {
            Owner(il, one, leaf);
            il.Emit(Loads(leaf), Last(leaf));
        }

        FieldReference Last(Leaf leaf) => Field(leaf.Path[leaf.Path.Length - 1]);

        FieldReference Field(FieldDefinition field) => field.Module == module ? field : module.ImportReference(field);

        FieldReference Field(Hop hop) => hop.Of == null ? Field(hop.Field)
            : module.ImportReference(new FieldReference(hop.Field.Name, hop.Field.FieldType, module.ImportReference(hop.Of)));

        // The variables a fill's lists are stored with, made for the first one
        sealed class ListLocals
        {
            public readonly MethodBody Body;
            public readonly VariableDefinition Elements, Element, Count, Stride, Had, Index;
            public readonly Dictionary<string, VariableDefinition> Lists = new Dictionary<string, VariableDefinition>();
            public readonly Dictionary<string, VariableDefinition> Values = new Dictionary<string, VariableDefinition>(); // A list of structs' element being made

            public ListLocals(MethodBody body, ModuleDefinition module)
            {
                Body = body;
                Elements = Variable(body, module.TypeSystem.IntPtr);
                Element = Variable(body, module.TypeSystem.IntPtr);
                Count = Variable(body, module.TypeSystem.Int32);
                Stride = Variable(body, module.TypeSystem.Int32);
                Had = Variable(body, module.TypeSystem.Int32);
                Index = Variable(body, module.TypeSystem.Int32);
            }
        }

        // A list field stored where it is, with nothing made once it has its room: the object's own List<T> (made
        // the first time, where the object had none), each element it has written over, the ones it lacks added, and
        // the ones past the frame's count taken off. A list of plain values (the same bytes in C# and in the game) is
        // first offered whole (IdentityWeave.Stored): the runtime leaves one that holds the frame's elements already
        // as it is and copies one that doesn't in one move, and each element is stored here only where it can't.
        // A list of structs of the game's own is made element by element, each of its values from its place inside the
        // game's element (`placeOf` loads a value's place), over what the list had there.
        void StoreList(ILProcessor il, ListLocals locals, Leaf leaf, VariableDefinition one, VariableDefinition row, VariableDefinition place, Action<Leaf> placeOf)
        {
            var type = leaf.List.Module == module ? leaf.List : (GenericInstanceType)module.ImportReference(leaf.List);
            if (!locals.Lists.TryGetValue(type.FullName, out var list)) locals.Lists[type.FullName] = list = Variable(locals.Body, type);
            // List<T>'s own T, as its methods' signatures name it
            if (type.ElementType.GenericParameters.Count == 0) type.ElementType.GenericParameters.Add(new GenericParameter(type.ElementType));
            var t = type.ElementType.GenericParameters[0];
            var int32 = module.TypeSystem.Int32;
            var element = module.ImportReference(leaf.Type);
            var whole = leaf.Kind == AsBytes || leaf.Kind == AsWhole;
            var have = Instruction.Create(OpCodes.Ldloc, whole ? list : row);
            var check = Instruction.Create(OpCodes.Ldloc, locals.Index);
            var loop = Instruction.Create(OpCodes.Ldloc, locals.Elements);
            var add = Instruction.Create(OpCodes.Ldloc, list);
            var next = Instruction.Create(OpCodes.Ldloc, locals.Index);
            var done = Instruction.Create(OpCodes.Nop);

            // list = one.field; if (list == null) one.field = list = new List<T>();
            Current(il, one, leaf);
            il.Emit(OpCodes.Stloc, list);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(OpCodes.Brtrue, have);
            il.Emit(OpCodes.Newobj, OfList(type, ".ctor", module.TypeSystem.Void));
            il.Emit(OpCodes.Stloc, list);
            Owner(il, one, leaf);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(Stores(leaf), Last(leaf));
            il.Append(have);
            if (whole)
            {
                // if (IdentityWeave.Stored(list, row, place, sizeof(T))) goto done;
                il.Emit(OpCodes.Ldloc, row);
                il.Emit(OpCodes.Ldloc, place);
                il.Emit(OpCodes.Sizeof, element);
                il.Emit(OpCodes.Call, Api("Stored", 4));
                il.Emit(OpCodes.Brtrue, done);
                il.Emit(OpCodes.Ldloc, row);
            }
            // elements = IdentityWeave.Elements(row, place, out count, out stride); had = list.Count;
            il.Emit(OpCodes.Ldloc, place);
            il.Emit(OpCodes.Ldloca, locals.Count);
            il.Emit(OpCodes.Ldloca, locals.Stride);
            il.Emit(OpCodes.Call, Api("Elements", 4));
            il.Emit(OpCodes.Stloc, locals.Elements);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(OpCodes.Callvirt, OfList(type, "get_Count", int32));
            il.Emit(OpCodes.Stloc, locals.Had);
            // for (index = 0; index < count; index++)
            il.Emit(OpCodes.Ldc_I4_0);
            il.Emit(OpCodes.Stloc, locals.Index);
            il.Emit(OpCodes.Br, check);
            // element = elements + index * stride;
            il.Append(loop);
            il.Emit(OpCodes.Ldloc, locals.Index);
            il.Emit(OpCodes.Ldloc, locals.Stride);
            il.Emit(OpCodes.Mul);
            il.Emit(OpCodes.Add);
            il.Emit(OpCodes.Stloc, locals.Element);
            // if (index < had) list[index] = value; else list.Add(value);
            il.Emit(OpCodes.Ldloc, locals.Index);
            il.Emit(OpCodes.Ldloc, locals.Had);
            il.Emit(OpCodes.Bge, add);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(OpCodes.Ldloc, locals.Index);
            Element(il, locals, leaf, element, () =>
            {
                il.Emit(OpCodes.Ldloc, list);
                il.Emit(OpCodes.Ldloc, locals.Index);
                il.Emit(OpCodes.Callvirt, OfList(type, "get_Item", t, int32));
            }, placeOf);
            il.Emit(OpCodes.Callvirt, OfList(type, "set_Item", module.TypeSystem.Void, int32, t));
            il.Emit(OpCodes.Br, next);
            il.Append(add);
            Element(il, locals, leaf, element, null, placeOf);
            il.Emit(OpCodes.Callvirt, OfList(type, "Add", module.TypeSystem.Void, t));
            il.Append(next);
            il.Emit(OpCodes.Ldc_I4_1);
            il.Emit(OpCodes.Add);
            il.Emit(OpCodes.Stloc, locals.Index);
            il.Append(check);
            il.Emit(OpCodes.Ldloc, locals.Count);
            il.Emit(OpCodes.Blt, loop);
            // if (had > count) list.RemoveRange(count, had - count);
            il.Emit(OpCodes.Ldloc, locals.Had);
            il.Emit(OpCodes.Ldloc, locals.Count);
            il.Emit(OpCodes.Ble, done);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(OpCodes.Ldloc, locals.Count);
            il.Emit(OpCodes.Ldloc, locals.Had);
            il.Emit(OpCodes.Ldloc, locals.Count);
            il.Emit(OpCodes.Sub);
            il.Emit(OpCodes.Callvirt, OfList(type, "RemoveRange", module.TypeSystem.Void, int32, int32));
            il.Append(done);
        }

        // One element of a list, from where locals.Element says: `had` loads what the list has there now (null: none),
        // which a reference that names the same entity still is
        void Element(ILProcessor il, ListLocals locals, Leaf leaf, TypeReference type, Action had, Action<Leaf> placeOf)
        {
            if (leaf.Kind == AsFields)
            {
                // value = had or default; each of its values stored into it; value
                if (!locals.Values.TryGetValue(type.FullName, out var value)) locals.Values[type.FullName] = value = Variable(locals.Body, type);
                if (had != null)
                {
                    had();
                    il.Emit(OpCodes.Stloc, value);
                }
                else
                {
                    il.Emit(OpCodes.Ldloca, value);
                    il.Emit(OpCodes.Initobj, type);
                }
                foreach (var sub in leaf.Subs) Inside(il, locals, sub, value, placeOf);
                il.Emit(OpCodes.Ldloc, value);
                return;
            }
            il.Emit(OpCodes.Ldloc, locals.Element);
            switch (leaf.Kind)
            {
            case AsBytes:
                il.Emit(OpCodes.Unaligned, (byte)1);
                il.Emit(OpCodes.Ldobj, type);
                break;
            case AsWhole:
                // IdentityWeave.Integer(element, stride << 24): the number in the width the list has it
                il.Emit(OpCodes.Ldloc, locals.Stride);
                il.Emit(OpCodes.Ldc_I4, 24);
                il.Emit(OpCodes.Shl);
                il.Emit(OpCodes.Call, Api("Integer", 2));
                Narrow(il, leaf.Whole);
                break;
            case AsRow:
                // IdentityWeave.Row<T>(element, stride << 24): the asset of the row the list has there
                il.Emit(OpCodes.Ldloc, locals.Stride);
                il.Emit(OpCodes.Ldc_I4, 24);
                il.Emit(OpCodes.Shl);
                il.Emit(OpCodes.Call, Generic("Row", 2, type));
                break;
            case AsPlayer:
                // IdentityWeave.Player(element, stride << 24): the player PurrNet has at the place the list has there
                il.Emit(OpCodes.Ldloc, locals.Stride);
                il.Emit(OpCodes.Ldc_I4, 24);
                il.Emit(OpCodes.Shl);
                il.Emit(OpCodes.Call, Api("Player", 2));
                break;
            case AsLetter:
                // IdentityWeave.Character(element, stride << 24): C#'s character of the code point the list has there
                il.Emit(OpCodes.Ldloc, locals.Stride);
                il.Emit(OpCodes.Ldc_I4, 24);
                il.Emit(OpCodes.Shl);
                il.Emit(OpCodes.Call, Api("Character", 2));
                break;
            default:
                il.Emit(OpCodes.Ldc_I4_0);
                if (had != null) had();
                else il.Emit(OpCodes.Ldnull);
                il.Emit(OpCodes.Call, Referring(type));
                break;
            }
        }

        // One value of a list's element stored into `value`, the element being made, from its place inside the game's
        // element (locals.Element): value.path = what the game has there
        void Inside(ILProcessor il, ListLocals locals, Leaf sub, VariableDefinition value, Action<Leaf> placeOf)
        {
            void Holder()
            {
                il.Emit(OpCodes.Ldloca, value);
                for (var k = 0; k + 1 < sub.Path.Length; k++) il.Emit(OpCodes.Ldflda, Field(sub.Path[k]));
            }
            var last = Last(sub);
            Holder();
            il.Emit(OpCodes.Ldloc, locals.Element);
            placeOf(sub);
            var of = module.ImportReference(sub.Type);
            switch (sub.Kind)
            {
            case AsBytes:
                il.Emit(OpCodes.Add);
                il.Emit(OpCodes.Unaligned, (byte)1);
                il.Emit(OpCodes.Ldobj, of);
                break;
            case AsWhole:
                il.Emit(OpCodes.Call, Api("Integer", 2));
                Narrow(il, sub.Whole);
                break;
            case AsReference:
                Holder();
                il.Emit(OpCodes.Ldfld, last);
                il.Emit(OpCodes.Call, Referring(of));
                break;
            case AsRow:
                il.Emit(OpCodes.Call, Generic("Row", 2, of));
                break;
            case AsPlayer:
                il.Emit(OpCodes.Call, Api("Player", 2));
                break;
            case AsLetter:
                il.Emit(OpCodes.Call, Api("Character", 2));
                break;
            default:
                Holder();
                il.Emit(OpCodes.Ldfld, last);
                il.Emit(OpCodes.Call, Api("Text", 3));
                break;
            }
            il.Emit(OpCodes.Stfld, last);
        }

        // A method of List<T>, named on the field's own List<T> as the assembly has it: nothing is referenced that
        // the assembly didn't reference
        static MethodReference OfList(GenericInstanceType list, string name, TypeReference returns, params TypeReference[] takes)
        {
            var method = new MethodReference(name, returns, list) { HasThis = true };
            foreach (var taken in takes) method.Parameters.Add(new ParameterDefinition(taken));
            return method;
        }

        // A separate IdentityPut<C> for release. Direct field stores also reach private fields and
        // auto-properties without running setters or recording writes for the next entity.
        MethodDefinition ClearLocals(Identity identity, List<FieldDefinition> locals)
        {
            var clear = new MethodDefinition("<Purr>ClearLocals", MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            clear.Parameters.Add(new ParameterDefinition(identity.Type));
            clear.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
            clear.Parameters.Add(new ParameterDefinition(new ArrayType(module.TypeSystem.Int32)));
            clear.Parameters.Add(new ParameterDefinition(module.TypeSystem.UInt64));
            var il = clear.Body.GetILProcessor();
            foreach (var field in locals)
            {
                il.Emit(OpCodes.Ldarg_0);
                il.Emit(OpCodes.Ldflda, field);
                il.Emit(OpCodes.Initobj, field.FieldType);
            }
            il.Emit(OpCodes.Ret);
            identity.Type.Methods.Add(clear);
            return clear;
        }

        // static void <Purr>Put(C one, IntPtr bytes, int[] at, ulong wrote): each [Local] field of `one` whose bit
        // `wrote` has, written into `bytes` (the entity's local fields), each of its values at at[its index]
        MethodDefinition Put(Identity identity)
        {
            var type = identity.Type;
            var put = new MethodDefinition(PutName, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            put.Parameters.Add(new ParameterDefinition("one", ParameterAttributes.None, type));
            put.Parameters.Add(new ParameterDefinition("bytes", ParameterAttributes.None, module.TypeSystem.IntPtr));
            put.Parameters.Add(new ParameterDefinition("at", ParameterAttributes.None, new ArrayType(module.TypeSystem.Int32)));
            put.Parameters.Add(new ParameterDefinition("wrote", ParameterAttributes.None, module.TypeSystem.UInt64));
            var il = put.Body.GetILProcessor();
            var index = 0;
            foreach (var state in identity.States)
            {
                if (!state.Sent) continue;
                // if ((wrote >> bit & 1) != 0)
                var skip = Instruction.Create(OpCodes.Nop);
                il.Emit(OpCodes.Ldarg_3);
                il.Emit(OpCodes.Ldc_I4, state.Bit);
                il.Emit(OpCodes.Shr_Un);
                il.Emit(OpCodes.Conv_I4);
                il.Emit(OpCodes.Ldc_I4_1);
                il.Emit(OpCodes.And);
                il.Emit(OpCodes.Brfalse, skip);
                foreach (var leaf in state.Leaves)
                {
                    il.Emit(OpCodes.Ldarg_1);
                    il.Emit(OpCodes.Ldarg_2);
                    il.Emit(OpCodes.Ldc_I4, index++);
                    il.Emit(OpCodes.Ldelem_I4);
                    if (leaf.Kind == AsBytes) il.Emit(OpCodes.Add);
                    il.Emit(OpCodes.Ldarg_0);
                    for (var k = 0; k + 1 < leaf.Path.Length; k++) il.Emit(OpCodes.Ldflda, Field(leaf.Path[k]));
                    il.Emit(OpCodes.Ldfld, Last(leaf));
                    switch (leaf.Kind)
                    {
                    case AsBytes:
                        il.Emit(OpCodes.Unaligned, (byte)1);
                        il.Emit(OpCodes.Stobj, module.ImportReference(leaf.Type));
                        break;
                    case AsWhole:
                        il.Emit(leaf.Whole == MetadataType.Byte || leaf.Whole == MetadataType.UInt16 || leaf.Whole == MetadataType.UInt32 || leaf.Whole == MetadataType.UInt64 ? OpCodes.Conv_U8 : OpCodes.Conv_I8);
                        il.Emit(OpCodes.Call, Api("Whole", 3));
                        break;
                    case AsReference:
                        Naming(il, leaf.Type);
                        break;
                    case AsRow:
                        il.Emit(OpCodes.Call, Generic("RowOf", 1, leaf.Type));
                        il.Emit(OpCodes.Call, Api("Whole", 3));
                        break;
                    case AsPlayer:
                        il.Emit(OpCodes.Call, Api("PlaceOf", 1));
                        il.Emit(OpCodes.Call, Api("Whole", 3));
                        break;
                    case AsLetter:
                        il.Emit(OpCodes.Conv_U8);
                        il.Emit(OpCodes.Call, Api("Whole", 3));
                        break;
                    default:
                        il.Emit(OpCodes.Call, Api("Hold", 3));
                        break;
                    }
                }
                il.Append(skip);
            }
            il.Emit(OpCodes.Ret);
            type.Methods.Add(put);
            return put;
        }

        // One of IdentityWeave's methods that takes a type, of `of`
        MethodReference Generic(string name, int parameters, TypeReference of)
        {
            var found = weave.Methods.First(m => m.Name == name && m.HasGenericParameters && m.Parameters.Count == parameters);
            var made = new GenericInstanceMethod(module.ImportReference(found));
            made.GenericArguments.Add(module.ImportReference(of));
            return made;
        }

        static VariableDefinition Variable(MethodBody body, TypeReference type)
        {
            var variable = new VariableDefinition(type);
            body.Variables.Add(variable);
            return variable;
        }

        // A long on the stack as an enum's own number
        static void Narrow(ILProcessor il, MetadataType to)
        {
            switch (to)
            {
            case MetadataType.SByte: il.Emit(OpCodes.Conv_I1); break;
            case MetadataType.Byte: il.Emit(OpCodes.Conv_U1); break;
            case MetadataType.Int16: il.Emit(OpCodes.Conv_I2); break;
            case MetadataType.UInt16: il.Emit(OpCodes.Conv_U2); break;
            case MetadataType.Int32: il.Emit(OpCodes.Conv_I4); break;
            case MetadataType.UInt32: il.Emit(OpCodes.Conv_U4); break;
            }
        }

        MethodReference Api(string name, int parameters, string second = null)
        {
            var found = weave.Methods.First(m => m.Name == name && m.Parameters.Count == parameters && !m.HasGenericParameters
                                                 && (second == null || m.Parameters[m.Parameters.Count - 1].ParameterType.FullName == second));
            return module.ImportReference(found);
        }

        // ---- Commands ----

        // A class as the lowering has it in its members' names: with the classes it is written in, `Right_Math`, but a
        // simulated class by its own name alone (Lowerer.Identity.cs, ClassInNames)
        string ClassInNames(TypeDefinition type) =>
            type.DeclaringType == null || identities.ContainsKey(type) ? type.Name : ClassInNames(type.DeclaringType) + "_" + type.Name;

        // As the lowering names a static method: its namespace's, its class's and its own, `Game.Mortars_Shoot` (the
        // generated game's namespace is no part of a name)
        string StaticName(MethodDefinition method)
        {
            var space = Outermost(method.DeclaringType).Namespace ?? "";
            const string game = Space + ".Game";
            if (space == game) space = "";
            else if (space.StartsWith(game + ".", StringComparison.Ordinal)) space = space.Substring(game.Length + 1);
            return (space.Length == 0 ? "" : space + ".") + ClassInNames(method.DeclaringType) + "_" + method.Name;
        }

        // ---- Workers ----

        // A worker's body is compiled into the game. Its host call only submits the copied arguments.
        void Worker(MethodDefinition method)
        {
            var type = method.DeclaringType;
            // What the lowering refuses is left as it is: C# runs it
            if (workerType == null || !method.IsStatic || method.HasGenericParameters || type.HasGenericParameters) return;
            if (!(method.ReturnType is GenericInstanceType task) || task.ElementType.Name != "PurrTask`1" || task.ElementType.Namespace != Space) return;
            if (method.Parameters.Any(p => p.ParameterType.IsByReference) || method.Body.Instructions.Count == 0) return;
            var kept = new FieldDefinition(CommandPrefix + method.Name, FieldAttributes.Private | FieldAttributes.Static, module.ImportReference(workerType));
            if (type.Fields.Any(f => f.Name == kept.Name)) return; // Two methods of a name: the lowering refuses them
            type.Fields.Add(kept);
            var marked = method.CustomAttributes.First(a => a.AttributeType.Name == "WorkerAttribute" && a.AttributeType.Namespace == Space);
            var priority = marked.ConstructorArguments.Count == 1 ? Convert.ToInt32(marked.ConstructorArguments[0].Value) : 0;

            method.DebugInformation.Scope = null;
            method.DebugInformation.SequencePoints.Clear();
            var body = method.Body = new MethodBody(method) { InitLocals = true };
            var worker = Variable(body, kept.FieldType);
            var prologue = body.GetILProcessor();
            var have = Instruction.Create(OpCodes.Stloc, worker);
            prologue.Emit(OpCodes.Ldsfld, kept);
            prologue.Emit(OpCodes.Dup);
            prologue.Emit(OpCodes.Brtrue, have);
            prologue.Emit(OpCodes.Pop);
            prologue.Emit(OpCodes.Ldstr, StaticName(method));
            prologue.Emit(OpCodes.Ldstr, type.Name + "." + method.Name);
            prologue.Emit(OpCodes.Ldc_I4, priority);
            Strings(prologue, method.Parameters.Select(p => p.Name).ToList());
            prologue.Emit(OpCodes.Newobj, module.ImportReference(workerType.Methods.First(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 4)));
            prologue.Emit(OpCodes.Dup);
            prologue.Emit(OpCodes.Stsfld, kept);
            prologue.Append(have);
            prologue.Emit(OpCodes.Ldloc, worker);
            prologue.Emit(OpCodes.Call, Api("Works", 1));
            for (var k = 0; k < method.Parameters.Count; k++)
            {
                prologue.Emit(OpCodes.Ldloc, worker);
                prologue.Emit(OpCodes.Ldc_I4, k);
                prologue.Emit(OpCodes.Ldarg, method.Parameters[k]);
                prologue.Emit(OpCodes.Call, Generic("Give", 3, method.Parameters[k].ParameterType));
            }
            prologue.Emit(OpCodes.Ldloc, worker);
            prologue.Emit(OpCodes.Call, Generic("Started", 1, task.GenericArguments[0]));
            prologue.Emit(OpCodes.Ret);
            changed = true;
        }

        // A [Command] method's body, replaced: the command is found in the running game the first time it is called
        // (IdentityCommand, kept in a static field of the class), each value the call passes is written where the
        // game has it, and it is sent: an identity's to the entity the object shows, a static one's to the entity its
        // first Entity parameter names, or to the match. What the match hands the method's code (the sender, a World,
        // a component) is no part of a call.
        void Command(MethodDefinition method)
        {
            var type = method.DeclaringType;
            identities.TryGetValue(type, out var identity);
            if (!method.IsStatic && identity == null) return;
            if (method.HasGenericParameters || type.HasGenericParameters) return;
            var purr = identity != null
                ? identity.Facts?.Commands.FirstOrDefault(c => c.Method == method.Name)?.Purr ?? identity.Component + "_" + method.Name
                : StaticName(method);

            var values = new List<State>();
            ParameterDefinition target = null;
            foreach (var parameter in method.Parameters)
            {
                var of = parameter.ParameterType;
                if (Marked(parameter, "SenderAttribute") || of.IsByReference) continue;
                if (method.IsStatic && of.FullName == Space + ".Entity" && target == null)
                {
                    // An instance already has a target. Every Entity it takes belongs to the payload.
                    target = parameter;
                    continue;
                }
                // An identity's command sends a simulated class (or an interface of them) it takes: the entity its
                // object shows, as the lowering reads it (Lowerer.Identity.References.cs, UsedAsEntity); a static
                // command is handed the component, as the match hands a system one
                if (!of.IsArray && (method.IsStatic || !IsReference(of)) && Handed(of)) continue;
                var value = new State { Argument = parameter, Name = parameter.Name };
                if (!Lay(value, of, new List<Hop>(), parameter.Name, 0) || !value.Leaves.All(CommandLeaf))
                {
                    value.Leaves.Clear();
                    value.Leaves.Add(new Leaf { Of = value, Name = parameter.Name, Type = of });
                    Say(Codes.Unpassed, false, method, null, $"{type.Name}.{method.Name} takes `{parameter.Name}`, but plain C# can't pass a {of.Name} to a command, so calls from plain C# send nothing. Pass plain values, text, structs with accessible fields or lists of plain values and structs without text or nested lists");
                }
                values.Add(value);
            }
            var fact = identity?.Facts?.Commands.FirstOrDefault(c => c.Method == method.Name);
            if (fact != null && fact.Payload != values.Count)
            {
                Say(Codes.Miscounted, true, method, null, $"{type.Name}.{method.Name} sends {fact.Payload} values in the game but {values.Count} in the compiled class ({Listed(values)}), so plain C# can't call it. The lowering and the package's post-processor read one of these parameters differently: pass that value as an Entity, a number or an enum instead, and report this with the method's signature");
                return;
            }

            var kept = new FieldDefinition(CommandPrefix + method.Name, FieldAttributes.Private | FieldAttributes.Static, module.ImportReference(commandType));
            if (type.Fields.Any(f => f.Name == kept.Name)) return; // Two methods of a name: the lowering refuses them
            type.Fields.Add(kept);

            var body = method.Body;
            body.Instructions.Clear();
            body.ExceptionHandlers.Clear();
            body.Variables.Clear();
            body.InitLocals = true;
            method.DebugInformation.SequencePoints.Clear();
            method.DebugInformation.Scope = null;
            method.DebugInformation.CustomDebugInformations.Clear();
            method.DebugInformation.StateMachineKickOffMethod = null;
            var command = Variable(body, kept.FieldType);
            var bytes = Variable(body, module.TypeSystem.IntPtr);
            var at = Variable(body, new ArrayType(module.TypeSystem.Int32));
            var il = body.GetILProcessor();
            var have = Instruction.Create(OpCodes.Stloc, command);
            var end = Instruction.Create(OpCodes.Nop);

            // command = kept ?? (kept = new IdentityCommand(purr, "Class.Method", names, sizes, kinds));
            il.Emit(OpCodes.Ldsfld, kept);
            il.Emit(OpCodes.Dup);
            il.Emit(OpCodes.Brtrue, have);
            il.Emit(OpCodes.Pop);
            il.Emit(OpCodes.Ldstr, purr);
            il.Emit(OpCodes.Ldstr, type.Name + "." + method.Name);
            var leaves = values.SelectMany(v => v.Leaves).ToList();
            Values(il, leaves);
            il.Emit(OpCodes.Newobj, module.ImportReference(commandType.Methods.First(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 5)));
            il.Emit(OpCodes.Dup);
            il.Emit(OpCodes.Stsfld, kept);
            il.Append(have);

            // if (!IdentityWeave.Begin(command[, this])) return;
            il.Emit(OpCodes.Ldloc, command);
            if (!method.IsStatic) il.Emit(OpCodes.Ldarg_0);
            il.Emit(OpCodes.Call, Api("Begin", method.IsStatic ? 1 : 2));
            il.Emit(OpCodes.Brfalse, end);
            il.Emit(OpCodes.Ldloc, command);
            il.Emit(OpCodes.Ldfld, module.ImportReference(commandType.Fields.First(f => f.Name == "Bytes")));
            il.Emit(OpCodes.Stloc, bytes);
            il.Emit(OpCodes.Ldloc, command);
            il.Emit(OpCodes.Ldfld, module.ImportReference(commandType.Fields.First(f => f.Name == "At")));
            il.Emit(OpCodes.Stloc, at);
            for (var k = 0; k < leaves.Count; k++)
            {
                var leaf = leaves[k];
                if (leaf.In != null || leaf.Kind == AsNone) continue;
                if (leaf.List != null) CommandList(body, il, command, at, leaf, k);
                else CommandWrite(il, command, bytes, at, leaf, k, null);
            }
            // IdentityWeave.Send(command, this | target | default(Entity));
            il.Emit(OpCodes.Ldloc, command);
            if (!method.IsStatic) il.Emit(OpCodes.Ldarg_0);
            else if (target != null) il.Emit(OpCodes.Ldarg, target);
            else
            {
                var none = Variable(body, module.ImportReference(api.GetType(Space + ".Entity")));
                il.Emit(OpCodes.Ldloca, none);
                il.Emit(OpCodes.Initobj, none.VariableType);
                il.Emit(OpCodes.Ldloc, none);
            }
            il.Emit(OpCodes.Call, Api("Send", 2, method.IsStatic ? Space + ".Entity" : Base));
            il.Append(end);
            if (method.ReturnType.MetadataType != MetadataType.Void)
            {
                // What a caller is handed where the method gives something back (a task): nothing
                var nothing = Variable(body, method.ReturnType);
                il.Emit(OpCodes.Ldloca, nothing);
                il.Emit(OpCodes.Initobj, method.ReturnType);
                il.Emit(OpCodes.Ldloc, nothing);
            }
            il.Emit(OpCodes.Ret);
            changed = true;
        }

        // The values a command's call sends, as C# has them, for what is said of a count that differs
        static string Listed(List<State> values) =>
            values.Count == 0 ? "none" : string.Join(", ", values.Select(v => v.Argument.ParameterType.Name + " " + v.Name));

        // Whether a parameter is what the match hands a command's code, as the lowering reads it: the World, a query,
        // a component, a singleton, an input or a scene, and the API's own values but an Entity (a PlayerID is
        // PurrNet's, and what the caller sends)
        bool Handed(TypeReference type)
        {
            var element = type.IsGenericInstance ? ((GenericInstanceType)type).ElementType : type;
            if (element.Namespace == Space && (element.Name == "World" || element.Name == "Query`1")) return true;
            var found = Resolve(element);
            if (found == null) return false;
            for (var at = found; at != null; at = at.BaseType == null ? null : Resolve(at.BaseType))
            {
                foreach (var implemented in at.Interfaces)
                {
                    var name = implemented.InterfaceType;
                    if (name.Namespace == Space && (name.Name == "IComponent" || name.Name == "ISingleton" || name.Name == "IInput" || name.Name == "IScene")) return true;
                }
            }
            return found.IsValueType && !found.IsEnum && found.Module.Assembly.Name.Name == ApiAssembly && (found.Namespace == Space || found.Namespace == Space + ".Builtins") && found.Name != "Entity";
        }

        void Strings(ILProcessor il, List<string> texts)
        {
            il.Emit(OpCodes.Ldc_I4, texts.Count);
            il.Emit(OpCodes.Newarr, module.TypeSystem.String);
            for (var i = 0; i < texts.Count; i++)
            {
                il.Emit(OpCodes.Dup);
                il.Emit(OpCodes.Ldc_I4, i);
                il.Emit(OpCodes.Ldstr, texts[i]);
                il.Emit(OpCodes.Stelem_Ref);
            }
        }

        // An int[] of `numbers`; one with a type in `sized` is that type's size as the runtime has it
        void Ints(ILProcessor il, List<int> numbers, List<TypeReference> sized, List<Leaf> fields = null)
        {
            il.Emit(OpCodes.Ldc_I4, numbers.Count);
            il.Emit(OpCodes.Newarr, module.TypeSystem.Int32);
            for (var i = 0; i < numbers.Count; i++)
            {
                il.Emit(OpCodes.Dup);
                il.Emit(OpCodes.Ldc_I4, i);
                if (fields != null && fields[i].Kind == AsCollection) il.Emit(OpCodes.Call, Generic("CollectionType", 0, fields[i].Type));
                else if (sized != null && sized[i] != null) il.Emit(OpCodes.Sizeof, module.ImportReference(sized[i]));
                else il.Emit(OpCodes.Ldc_I4, numbers[i]);
                il.Emit(OpCodes.Stelem_I4);
            }
        }

        // ---- The attributes ----

        bool stampsMissed;

        void Stamp(Identity identity)
        {
            var type = identity.Type;
            // No object holds an abstract class itself: each class under it is stamped
            if (type.IsAbstract) return;
            var disallow = UnityType("DisallowMultipleComponent")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 0);
            var require = UnityType("RequireComponent")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 1);
            if (disallow == null || require == null)
            {
                if (!stampsMissed)
                    Say(Codes.NoUnity, true, null, null, "UnityEngine.DisallowMultipleComponent or RequireComponent wasn't found, so the editor won't enforce what simulated classes need. This Unity version may be unsupported. Update the package or report this");
                stampsMissed = true;
                return;
            }
            if (!type.CustomAttributes.Any(a => a.AttributeType.FullName == "UnityEngine.DisallowMultipleComponent"))
            {
                type.CustomAttributes.Add(new CustomAttribute(module.ImportReference(disallow)));
                changed = true;
            }
            if (identity.Facts == null) return;
            var imported = module.ImportReference(require);
            foreach (var needed in identity.Facts.Requires)
            {
                // A component that is a class is a simulated class, which Unity can require; a struct is the
                // simulation's alone, and the bake's to check. Box3D's Body is what the class's code reads of its
                // object's PurrRigidbody (Lowerer.Unity.Physics.cs), which the bake makes it from: the package's class
                // is the one to require, and never Unity's Rigidbody, which is Unity's physics' own. Box2D's Body is
                // its PurrRigidbody2D, the same way (Lowerer.Unity.Physics2D.cs), and Box3D's CharacterController
                // Unity's (Lowerer.Unity.Controller.cs), whose capsule and filter the bake writes with it. Box3D's Wheel
                // is its PurrWheelCollider (Lowerer.Unity.Physics.Wheels.cs), and its Car the PurrCar
                // (Lowerer.Unity.Physics.Cars.cs), and Box2D's CharacterController its PurrCharacterController2D. Navigation's Agent is its PurrNavMeshAgent, its Obstacle Unity's
                // NavMeshObstacle, and its Link Unity's NavMeshLink, or the older OffMeshLink (Lowerer.Unity.Agents.cs).
                // And Tiles' Tilemap and CellGrid are Unity's Tilemap and Grid (Lowerer.Unity.Tilemaps.cs)
                string name;
                if (needed == "Box3D.Body")
                {
                    if (identity.Facts.Requires.Contains("Box3D.CharacterController")) continue;
                    name = PurrBodyType;
                }
                else if (needed == "Box2D.Body")
                    name = PurrBody2DType;
                else if (needed == "Box3D.Wheel")
                    name = PurrWheelType;
                else if (needed == "Box3D.Car")
                    name = PurrCarType;
                else if (needed == "Box2D.CharacterController")
                    name = PurrController2DType;
                else if (needed == "Navigation.Agent")
                    name = PurrAgentType;
                else if (needed == "Navigation.Obstacle")
                    name = ObstacleType;
                else if (needed == "Navigation.Link")
                    name = Uses(type, OldLinkType) ? OldLinkType : LinkType;
                else if (needed == "Tiles.Tilemap")
                    name = TilemapType;
                else if (needed == "Tiles.CellGrid")
                    name = GridType;
                else if (needed == "Box3D.CharacterController")
                    name = Uses(type, PurrControllerType) ? "PurrNet.Cheetah.PurrCharacterController" : "UnityEngine.CharacterController";
                else if (!facts.ClassOfComponent.TryGetValue(needed, out name))
                    continue;
                var found = ClassNamed(name);
                if (found == null)
                {
                    Say(Codes.Unreferenced, false, null, null, $"{type.Name} needs `{needed}`, but its assembly doesn't reference {name}, so the editor won't add it with {type.Name}. Reference the assembly that has it, or add it yourself");
                    continue;
                }
                // A class's own, and one above it, whose component its entity has with it: the object's one script
                // is both (a Harvester is its Unit)
                if (found == type || Above(type, found)) continue;
                var already = type.CustomAttributes.Any(a => a.AttributeType.FullName == "UnityEngine.RequireComponent"
                                                              && a.ConstructorArguments.Any(v => v.Value is TypeReference had && had.FullName == found.FullName));
                if (already) continue;
                var attribute = new CustomAttribute(imported);
                attribute.ConstructorArguments.Add(new CustomAttributeArgument(imported.Parameters[0].ParameterType, module.ImportReference(found)));
                type.CustomAttributes.Add(attribute);
                changed = true;
            }
        }

        bool savesMissed;

        // Each field typed by an interface the code reaches entities through (IHittable mark), or a list of one, which
        // Unity doesn't save, given a field it does, under the name the facts say (<mark>k__BackingField, which the
        // Inspector shows as the field's own name): of SimulatedIdentity, [SerializeField], read again from the
        // field's own name and its former ones (a reference saved while it was typed by a class), and marked
        // [IdentityThrough(typeof(IHittable))], for the Inspector to take only an object with a class that implements
        // it (PurrThroughDrawer). The bake reads the entity from it; nothing of the simulation's or of plain C#'s does,
        // and the interface field is the fill's, as any reference. An abstract class's too: its fields are its
        // subclasses' objects'.
        void Save(Identity identity)
        {
            if (identity.Facts == null) return;
            var type = identity.Type;
            foreach (var fact in identity.Facts.Fields)
            {
                if (fact.Saved == null || fact.Key == null || type.Fields.Any(f => f.Name == fact.Saved)) continue;
                var field = type.Fields.FirstOrDefault(f => f.Name == fact.Key && !f.IsStatic);
                if (field == null) continue;
                var list = field.FieldType as GenericInstanceType;
                if (list != null && (list.ElementType.FullName != ListName || list.GenericArguments.Count != 1)) list = null;
                var face = list != null ? list.GenericArguments[0] : field.FieldType;
                if (!IsThrough(face)) continue;
                var serialize = UnityType("SerializeField")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 0);
                var formerly = UnityType("FormerlySerializedAsAttribute", "UnityEngine.Serialization")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 1);
                var through = api.GetType(Space + ".IdentityThroughAttribute")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 1);
                if (serialize == null || formerly == null || through == null)
                {
                    if (!savesMissed)
                        Say(Codes.NoUnity, true, null, null, "UnityEngine.SerializeField, FormerlySerializedAsAttribute or PurrNet.Cheetah.IdentityThroughAttribute wasn't found, so interface fields won't show in the Inspector. This Unity version may be unsupported. Update the package or report this");
                    savesMissed = true;
                    return;
                }
                TypeReference held = module.ImportReference(api.GetType(Base));
                if (list != null)
                {
                    var of = new GenericInstanceType(module.ImportReference(list.ElementType));
                    of.GenericArguments.Add(held);
                    held = of;
                }
                var saved = new FieldDefinition(fact.Saved, FieldAttributes.Private, held);
                saved.CustomAttributes.Add(new CustomAttribute(module.ImportReference(serialize)));
                var formerlyRef = module.ImportReference(formerly);
                var names = new List<string> { field.Name };
                foreach (var had in field.CustomAttributes)
                {
                    if (had.AttributeType.FullName == "UnityEngine.Serialization.FormerlySerializedAsAttribute" && had.ConstructorArguments.Count == 1 && had.ConstructorArguments[0].Value is string name && !names.Contains(name))
                        names.Add(name);
                }
                foreach (var name in names)
                {
                    var attribute = new CustomAttribute(formerlyRef);
                    attribute.ConstructorArguments.Add(new CustomAttributeArgument(module.TypeSystem.String, name));
                    saved.CustomAttributes.Add(attribute);
                }
                var throughRef = module.ImportReference(through);
                var marked = new CustomAttribute(throughRef);
                marked.ConstructorArguments.Add(new CustomAttributeArgument(throughRef.Parameters[0].ParameterType, module.ImportReference(face)));
                saved.CustomAttributes.Add(marked);
                type.Fields.Add(saved);
                changed = true;
            }
        }

        const string PurrBodyType = "PurrNet.Cheetah.PurrRigidbody", PurrBody2DType = "PurrNet.Cheetah.PurrRigidbody2D";
        const string PurrControllerType = "PurrNet.Cheetah.PurrCharacterController", PurrWheelType = "PurrNet.Cheetah.PurrWheelCollider", PurrCarType = "PurrNet.Cheetah.PurrCar";
        const string PurrController2DType = "PurrNet.Cheetah.PurrCharacterController2D";
        const string PurrAgentType = "PurrNet.Cheetah.PurrNavMeshAgent", ObstacleType = "UnityEngine.AI.NavMeshObstacle";
        const string LinkType = "Unity.AI.Navigation.NavMeshLink", OldLinkType = "UnityEngine.AI.OffMeshLink";
        const string TilemapType = "UnityEngine.Tilemaps.Tilemap", GridType = "UnityEngine.Grid", TileType = "UnityEngine.Tilemaps.TileBase";

        static bool IsLink(TypeReference type) => type.FullName == LinkType || type.FullName == OldLinkType;

        // Whether the class's own code names the type `of`
        static bool Uses(TypeDefinition type, string of)
        {
            foreach (var f in type.Fields)
                if (f.FieldType.FullName == of) return true;
            foreach (var m in type.Methods)
            {
                foreach (var p in m.Parameters)
                    if (p.ParameterType.FullName == of) return true;
                if (!m.HasBody) continue;
                foreach (var v in m.Body.Variables)
                    if (v.VariableType.FullName == of) return true;
                foreach (var ins in m.Body.Instructions)
                    if (ins.Operand is MethodReference mr && mr.DeclaringType?.FullName == of
                        || ins.Operand is GenericInstanceMethod gim && gim.GenericArguments.Any(a => a.FullName == of))
                        return true;
            }
            return false;
        }

        // Whether `above` is a class `type` derives from
        bool Above(TypeDefinition type, TypeDefinition above)
        {
            var depth = 0;
            for (var at = type.BaseType == null ? null : Resolve(type.BaseType); at != null && depth < 64; at = at.BaseType == null ? null : Resolve(at.BaseType), depth++)
            {
                if (at == above || at.FullName == above.FullName) return true;
            }
            return false;
        }

        ModuleDefinition coreModule;
        bool coreLooked;

        // Unity's own assembly with MonoBehaviour and the attributes: the one SimulatedIdentity's base is in
        ModuleDefinition Core()
        {
            if (coreLooked) return coreModule;
            coreLooked = true;
            var identity = api.GetType(Base);
            for (var at = identity; at != null; at = at.BaseType == null ? null : Resolve(at.BaseType))
            {
                if (at.FullName == "UnityEngine.MonoBehaviour") coreModule = at.Module;
            }
            return coreModule;
        }

        // One of UnityEngine's own types, by its name: in the assembly MonoBehaviour is in, or where that assembly
        // says it is now. Unity 7000 keeps RuntimeInitializeOnLoadMethodAttribute in another module than Unity 6000
        // does, and the first one forwards to it.
        TypeDefinition UnityType(string name, string space = "UnityEngine")
        {
            var core = Core();
            if (core == null) return null;
            var found = core.GetType(space, name);
            if (found != null || !core.HasExportedTypes) return found;
            foreach (var moved in core.ExportedTypes)
            {
                if (moved.Namespace != space || moved.Name != name || moved.DeclaringType != null) continue;
                try
                {
                    return moved.Resolve();
                }
                catch (AssemblyResolutionException)
                {
                    return null;
                }
            }
            return null;
        }

        TypeDefinition ClassNamed(string metadataName)
        {
            var name = metadataName.Replace('+', '/');
            var found = module.GetType(name);
            if (found != null) return found;
            foreach (var reference in module.AssemblyReferences)
            {
                found = Resolve(reference)?.MainModule.GetType(name);
                if (found != null) return found;
            }
            return null;
        }

        // ---- Said as the assembly loads ----

        // static class PurrNet.Cheetah.Woven.Identities { [RuntimeInitializeOnLoadMethod(SubsystemRegistration)]
        // static void Register() }: each simulated class of the assembly, each field of another assembly's class its
        // plain code reads, each class its plain code asks for, and each class a [Local] field of which it writes
        void Registration()
        {
            var holder = new TypeDefinition(WovenSpace, WovenType, TypeAttributes.NotPublic | TypeAttributes.Abstract | TypeAttributes.Sealed | TypeAttributes.BeforeFieldInit, module.TypeSystem.Object);
            var register = new MethodDefinition(WovenMethod, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            var onLoad = UnityType("RuntimeInitializeOnLoadMethodAttribute")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 1);
            var when = UnityType("RuntimeInitializeLoadType")?.Fields.FirstOrDefault(f => f.Name == "SubsystemRegistration");
            if (onLoad == null || when == null || !when.HasConstant)
            {
                Say(Codes.NoUnity, true, null, null, "UnityEngine.RuntimeInitializeOnLoadMethodAttribute wasn't found, so this assembly's simulated classes won't run. This Unity version may be unsupported. Update the package or report this");
                return;
            }
            var imported = module.ImportReference(onLoad);
            var attribute = new CustomAttribute(imported);
            attribute.ConstructorArguments.Add(new CustomAttributeArgument(imported.Parameters[0].ParameterType, when.Constant));
            register.CustomAttributes.Add(attribute);

            var il = register.Body.GetILProcessor();
            var declare = weave.Methods.First(m => m.Name == "Class" && m.HasGenericParameters);
            // System.Type.GetTypeFromHandle, named in the assembly's own core library
            var systemType = new TypeReference("System", "Type", module, module.TypeSystem.CoreLibrary);
            var typeOf = new MethodReference("GetTypeFromHandle", systemType, systemType);
            typeOf.Parameters.Add(new ParameterDefinition(new TypeReference("System", "RuntimeTypeHandle", module, module.TypeSystem.CoreLibrary, true)));
            foreach (var identity in ordered)
            {
                // IdentityWeave.Class<C>(component, values, sizes, kinds, read, exact, any, plain);
                il.Emit(OpCodes.Ldstr, identity.Component);
                Values(il, identity.Shown ?? new List<Leaf>());
                il.Emit(OpCodes.Ldc_I4, identity.Read);
                Delegate(il, fillType, identity.Type, identity.Fill);
                Delegate(il, fillType, identity.Type, identity.FillAny);
                il.Emit(identity.Plain ? OpCodes.Ldc_I4_1 : OpCodes.Ldc_I4_0);
                var call = new GenericInstanceMethod(module.ImportReference(declare));
                call.GenericArguments.Add(identity.Type);
                il.Emit(OpCodes.Call, call);
                if (identity.ClearLocals == null) continue;
                // Locals with no field layout registers the release callback, even for view-only fields.
                call = new GenericInstanceMethod(module.ImportReference(weave.Methods.First(m => m.Name == "Locals" && m.HasGenericParameters)));
                call.GenericArguments.Add(identity.Type);
                il.Emit(OpCodes.Ldnull);
                il.Emit(OpCodes.Ldnull);
                il.Emit(OpCodes.Ldnull);
                Delegate(il, putType, identity.Type, identity.ClearLocals);
                il.Emit(OpCodes.Call, call);
                if (identity.Put == null) continue;
                // IdentityWeave.Locals<C>(values, sizes, kinds, put);
                Values(il, identity.Sent);
                Delegate(il, putType, identity.Type, identity.Put);
                il.Emit(OpCodes.Call, call);
            }
            SayViews(il, typeOf); // After the classes they are methods of
            foreach (var read in readElsewhere)
            {
                il.Emit(OpCodes.Ldtoken, module.ImportReference(read.Key));
                il.Emit(OpCodes.Call, typeOf);
                il.Emit(OpCodes.Ldstr, read.Value);
                il.Emit(OpCodes.Call, Api("Reads", 2));
            }
            foreach (var type in asked)
            {
                il.Emit(OpCodes.Ldtoken, module.ImportReference(type));
                il.Emit(OpCodes.Call, typeOf);
                il.Emit(OpCodes.Call, Api("Asks", 1));
            }
            foreach (var type in written)
            {
                il.Emit(OpCodes.Ldtoken, module.ImportReference(type));
                il.Emit(OpCodes.Call, typeOf);
                il.Emit(OpCodes.Call, Api("Writes", 1));
            }
            SayStatics(il, typeOf);
            il.Emit(OpCodes.Ret);
            holder.Methods.Add(register);
            module.Types.Add(holder);
            changed = true;
        }

        // Values as IdentityWeave is told them: their names, their bytes in C# and their kinds
        void Values(ILProcessor il, List<Leaf> values)
        {
            Strings(il, values.Select(l => l.Name).ToList());
            Ints(il, values.Select(l => l.Bytes).ToList(), values.Select(l => l.Kind == AsBytes && l.Size < 0 ? l.Type : null).ToList(), values);
            Ints(il, values.Select(l => l.Kinds).ToList(), null);
        }

        // new IdentityFill<C>(null, &fill) (or IdentityPut<C>), or null for none
        void Delegate(ILProcessor il, TypeDefinition delegateType, TypeDefinition of, MethodDefinition fill)
        {
            if (fill == null)
            {
                il.Emit(OpCodes.Ldnull);
                return;
            }
            var made = new GenericInstanceType(module.ImportReference(delegateType));
            made.GenericArguments.Add(of);
            var constructor = new MethodReference(".ctor", module.TypeSystem.Void, made) { HasThis = true };
            constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.Object));
            constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
            il.Emit(OpCodes.Ldnull);
            il.Emit(OpCodes.Ldftn, fill);
            il.Emit(OpCodes.Newobj, constructor);
        }

        // ---- What is said ----

        // The codes of what the post-processor says, PCS0600 to PCS0699 (the lowering's analyzer has PCS0601 alone, for Godot's
        // plain code and for [OnChanged(...), Local] handlers: Lowerer.Identity.Unshown.cs), so a
        // tool that reads diagnostics by their code finds them: `Assets/Hud.cs(12,9): warning PCS0601: ...`
        public static class Codes
        {
            public const string Failed = "PCS0600";       // Post-processing an assembly failed: the package's bug
            public const string Unread = "PCS0601";       // A field plain C# reads, of a kind it isn't shown
            public const string UnreadStatic = "PCS0602"; // ...a static
            public const string Unsent = "PCS0603";       // A [Local] field plain C# writes, of a kind a write can't pass
            public const string Overwritten = "PCS0604";  // ...that the simulation's code only writes
            public const string Unpassed = "PCS0605";     // A command's parameter plain C# can't pass
            public const string Miscounted = "PCS0606";   // A command the lowering counts otherwise
            public const string NoFacts = "PCS0607";      // The lowering's facts file missing or unreadable
            public const string Unreferenced = "PCS0608"; // A class a simulated class needs, in no referenced assembly
            public const string Mismatched = "PCS0609";   // A class's Views, raises or shown lines otherwise than its facts
            public const string NoUnity = "PCS0610";      // One of Unity's types the package needs, not found
            public const string StructLookup = "PCS0611"; // A match component struct requested from Unity in plain code
        }

        void Say(string code, bool error, MethodDefinition method, Instruction at, string text)
        {
            if (scansMatchOnly && !error) return;
            var message = new WeaveMessage { Error = error, Code = code, Text = text };
            if (method != null && method.DebugInformation.HasSequencePoints)
            {
                SequencePoint best = null;
                foreach (var point in method.DebugInformation.SequencePoints)
                {
                    if (point.IsHidden) continue;
                    if (at != null && point.Offset > at.Offset) break;
                    best = point;
                    if (at == null) break;
                }
                if (best != null)
                {
                    message.File = InProject(best.Document.Url);
                    message.Line = best.StartLine;
                    message.Column = best.StartColumn;
                }
            }
            said.Add(message);
        }

        // A file by its path in Unity's project, with '/', as the C# compiler's own messages have it: Unity looks it up in
        // the AssetDatabase, which warns of a whole path, and the symbols have no other. One outside the project stays whole
        string InProject(string file)
        {
            if (string.IsNullOrEmpty(project) || string.IsNullOrEmpty(file)) return file;
            var path = file.Replace('\\', '/');
            var folder = project.Replace('\\', '/').TrimEnd('/') + "/";
            return path.StartsWith(folder, StringComparison.OrdinalIgnoreCase) ? path.Substring(folder.Length) : file;
        }
    }
}
