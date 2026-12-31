// A simulated class's [View] and [On<T>, Local] methods: plain C# on its object, which the
// lowering writes no Purr for and records in the facts (`views`). Here:
//
//   - each is plain code, as Update is (Scan): the fields it reads are stored for it each frame, and a [Local] field it
//     writes is sent where the simulation's code reads it; and it keeps its name, as a [Command] does, so plain C# may
//     call it (IdentityMessages.Hide leaves it);
//   - a static call of each is written into the class, which hands the method what it takes, as this frame has it:
//
//       internal static void <Purr>View0(SimulatedIdentity one)               // [View] void Show(in Owner owner, Session session)
//       {
//           Owner a0; if (!IdentityWeave.TryReadOn<Owner>(one, out a0)) return;  // a component: where it has one
//           Session a1 = IdentityWeave.Single<Session>();                             // a singleton
//           ((Body)one).Show(in a0, a1);
//       }
//       internal static void <Purr>Heard0(SimulatedIdentity one, Hit heard) => ((Body)one).ShowHit(heard);
//
//     another class on its object is IdentityWeave.Get<T>(one) (the call is skipped where there is none), the
//     object's PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar, PurrCharacterController, PurrCharacterController2D, PurrNavMeshAgent, NavMeshObstacle, NavMeshLink, Tilemap, Grid or PurrAnimator
//     IdentityWeave.Own<T>(one) (found once and kept; skipped the same), and the entity `one.entity`;
//   - each is said to IdentityWeave as the assembly loads, after its class (IdentityWeave.View, IdentityWeave.Heard<T>),
//     and the runtime calls them (Runtime/CSharp/PurrViews.cs).

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        const string ViewPrefix = "<Purr>View", HeardPrefix = "<Purr>Heard", StaticViewPrefix = "<Purr>StaticView", WaitsPrefix = "<Purr>Waits", StaticWaitsPrefix = "<Purr>StaticWaits";

        // The methods the facts say are plain C# the runtime calls, which keep their names...
        readonly HashSet<MethodDefinition> moved = new HashSet<MethodDefinition>();

        // ...and each with its call, said as the assembly loads
        sealed class ViewCall
        {
            public TypeDefinition Class;
            public IdentityFacts.View Said;
            public MethodDefinition Method, Call;
            public TypeReference Event; // An [On<T>, Local]'s event
        }

        readonly List<ViewCall> viewCalls = new List<ViewCall>();
        readonly List<TypeReference> subscribedEvents = new List<TypeReference>();
        readonly HashSet<string> subscribedEventsSeen = new HashSet<string>();

        // Plain-C# PurrEvents.Subscribe<T> / SimulatedIdentity.Subscribe<T>: remember concrete event types so
        // Registration emits IdentityWeave.Subscribed<T>() for IL2CPP/AOT safety.
        void SubscribedEvent(MethodReference called)
        {
            if (!(called is GenericInstanceMethod generic) || generic.GenericArguments.Count != 1 || called.Name != "Subscribe") return;
            var on = called.DeclaringType.FullName;
            if (on != Space + ".PurrEvents" && on != Base) return;
            var ev = generic.GenericArguments[0];
            if (ev.IsGenericParameter || !ev.IsValueType) return;
            if (!subscribedEventsSeen.Add(ev.FullName)) return;
            subscribedEvents.Add(module.ImportReference(ev));
            RefersWithin(ev);
        }

        // Before anything is read of the assembly's code: the methods the facts name are no method the simulation runs
        void Unlower()
        {
            if (facts == null) return;
            foreach (var view in facts.StaticViews)
            {
                var type = module.GetType(view.Class.Replace('+', '/'));
                var method = type == null ? null : DeclaredStatic(type, view);
                if (method == null) continue;
                lowered.Remove(method);
                moved.Add(method);
            }
            foreach (var said in facts.ByClass.Values)
            {
                if (said.Views.Count == 0) continue;
                var type = module.GetType(said.Class.Replace('+', '/'));
                if (type == null) continue;
                foreach (var view in said.Views)
                {
                    var method = Declared(type, view);
                    if (method == null) continue;
                    lowered.Remove(method);
                    moved.Add(method);
                }
            }
        }

        static MethodDefinition Declared(TypeDefinition type, IdentityFacts.View view) =>
            type.Methods.FirstOrDefault(m => m.Name == view.Method && !m.IsStatic && m.HasBody && m.Parameters.Count == view.Takes.Count);

        static MethodDefinition DeclaredStatic(TypeDefinition type, IdentityFacts.StaticView view) =>
            type.Methods.FirstOrDefault(m => m.Name == view.Method && m.IsStatic && m.HasBody && m.Parameters.Count == view.Takes.Count);

        // A static [View] and its call, said as the assembly loads: once a frame, or with the entities it goes through,
        // a component's rows (`Over`, a struct) or a simulated class's objects (`Over`, the class)
        sealed class StaticViewCall
        {
            public TypeDefinition Class;
            public IdentityFacts.StaticView Said;
            public MethodDefinition Call;
            public TypeReference Over;
            public bool OverClass;
            public bool OverVerified; // A component's rows of the confirmed world: its components all [Verified]
        }

        readonly List<StaticViewCall> staticViewCalls = new List<StaticViewCall>();

        // ---- Static [ViewCall]s ----

        // A static [ViewCall] is written twice by one compile, as a View is (the two halves of a class's shown lines):
        // the lowering makes each call of it a made event with the method's number and records it (the facts'
        // `viewCalls`), and the generator writes, in a part of its class, that number as a constant
        // (`Purr__CallLine<n>`) and what plays it (`Purr__Called`). A build in which they disagree would play another
        // method, or none: it is refused here. What agrees is said as the assembly loads:
        //   IdentityWeave.ViewCall(typeof(Banner), 554991816, Banner.Purr__Called)
        const string CalledName = "Purr__Called", CallLinePrefix = "Purr__CallLine";

        sealed class ViewCallPlayed
        {
            public TypeDefinition Class;
            public MethodDefinition Plays;
            public int Id;
        }

        readonly List<ViewCallPlayed> viewCallsPlayed = new List<ViewCallPlayed>();

        void ViewCalls()
        {
            if (facts == null) return;
            var name = module.Assembly.Name.Name;
            void Disagree(TypeDefinition type, IdentityFacts.ViewCall call, string what) =>
                Say(Codes.Mismatched, true, type?.Methods.FirstOrDefault(m => m.Name == call.Method && m.IsStatic && m.DebugInformation.HasSequencePoints), null,
                    $"The [ViewCall] {(type != null ? type.Name : call.Class)}.{call.Method} doesn't match Library/Purr/csharp/{name}.identities.json: {what}. Reimport a script of {name} to compile it again. If this stays, delete Library/Purr/csharp and Library/Bee, reopen the project and report it");
            var said = new HashSet<string>();
            foreach (var call in facts.ViewCalls)
            {
                var type = module.GetType(call.Class.Replace('+', '/'));
                said.Add(call.Class.Replace('+', '/') + "::" + call.Constant);
                if (type == null)
                {
                    Disagree(null, call, $"the compiled assembly has no class `{call.Class}`");
                    continue;
                }
                var plays = type.Methods.FirstOrDefault(m => m.Name == CalledName && m.IsStatic && m.Parameters.Count == 2);
                var number = type.Fields.FirstOrDefault(f => f.Name == call.Constant);
                string differs = null;
                if (!type.Methods.Any(m => m.Name == call.Method && m.IsStatic && m.Parameters.Count == call.Values)) differs = $"the compiled class has no static `{call.Method}` taking {Count(call.Values, "value")}";
                else if (plays == null) differs = $"the compiled class has no `{CalledName}` to play it";
                else if (number == null || !number.HasConstant || !(number.Constant is int)) differs = $"the compiled class has no number `{call.Constant}`";
                else if ((int)number.Constant != call.Id) differs = $"the game sends {call.Id} for it, but the compiled class plays {(int)number.Constant}";
                if (differs != null)
                {
                    Disagree(type, call, differs);
                    continue;
                }
                viewCallsPlayed.Add(new ViewCallPlayed { Class = type, Plays = plays, Id = call.Id });
            }
            // ...and by the classes: a number the file hasn't
            foreach (var type in module.Types.SelectMany(Nested))
            {
                foreach (var field in type.Fields)
                {
                    if (!field.Name.StartsWith(CallLinePrefix, StringComparison.Ordinal) || said.Contains(type.FullName + "::" + field.Name)) continue;
                    Say(Codes.Mismatched, true, null, null, $"{type.Name}'s [ViewCall]s don't match Library/Purr/csharp/{name}.identities.json: the compiled class has `{field.Name}`, which isn't in the file. Reimport a script of {name} to compile it again. If this stays, delete Library/Purr/csharp and Library/Bee, reopen the project and report it");
                    break;
                }
            }
        }

        static IEnumerable<TypeDefinition> Nested(TypeDefinition type)
        {
            yield return type;
            foreach (var inner in type.NestedTypes)
                foreach (var found in Nested(inner))
                    yield return found;
        }

        // The static [View]s' calls, `<Purr>StaticView<n>` in the view's class
        void StaticViews()
        {
            if (facts == null) return;
            var n = new Dictionary<TypeDefinition, int>();
            foreach (var view in facts.StaticViews)
            {
                var type = module.GetType(view.Class.Replace('+', '/'));
                var method = type == null ? null : DeclaredStatic(type, view);
                var why = type == null ? $"the compiled assembly has no class `{view.Class}`"
                    : method == null ? $"the compiled class has no static `{view.Method}` taking {Count(view.Takes.Count, "parameter")}"
                    : UnlikeStatic(method, view);
                if (why != null)
                {
                    Say(Codes.Mismatched, true, method ?? type?.Methods.FirstOrDefault(m => m.Name == view.Method), null,
                        $"{(type != null ? type.Name : view.Class)}.{view.Method} doesn't match Library/Purr/csharp/{module.Assembly.Name.Name}.identities.json: {why}. Reimport a script of {module.Assembly.Name.Name} to compile it again");
                    continue;
                }
                n.TryGetValue(type, out var at);
                n[type] = at + 1;
                var made = new StaticViewCall { Class = type, Said = view };
                if (view.Each)
                {
                    // What it goes through: the first simulated class it takes, else the first component, else the
                    // first [With]'s: a class's objects are what show entities, fewer than a component's rows
                    int Find(string what) => view.Takes.FindIndex(t => t == what || t == "in " + what);
                    var identity = Find("identity");
                    var component = Find("component");
                    var own = Find("own");
                    var confirmedOnly = view.Takes.FindIndex(t => Taken(t).Verified && Taken(t).What == "component");
                    var with = Filters(method, "WithAttribute");
                    // ...and where it takes components [Verified] alone, the confirmed world's rows of the first
                    made.OverVerified = identity < 0 && component < 0 && with.Count == 0 && confirmedOnly >= 0;
                    var over = identity >= 0 ? Bare(method.Parameters[identity].ParameterType)
                        : component >= 0 ? Bare(method.Parameters[component].ParameterType)
                        : made.OverVerified ? Bare(method.Parameters[confirmedOnly].ParameterType)
                        : with.FirstOrDefault(w => IsIdentity(Resolve(w))) ?? with.FirstOrDefault()
                            ?? (own >= 0 ? Bare(method.Parameters[own].ParameterType) : null);
                    if (over == null)
                    {
                        Say(Codes.Mismatched, true, method, null, $"{type.Name}.{view.Method} runs for each entity but names no component, simulated class or [With]. Reimport a script of {module.Assembly.Name.Name} to compile it again");
                        continue;
                    }
                    made.Over = module.ImportReference(over);
                    made.OverClass = IsIdentity(Resolve(over));
                    // The class gone through, and each other class taken, is one the frame lists the objects of
                    foreach (var p in method.Parameters.Select(p => Bare(p.ParameterType)).Concat(with).Concat(Filters(method, "WithoutAttribute")))
                    {
                        var named = module.ImportReference(p);
                        if (IsIdentity(Resolve(p)) && askedSeen.Add(named.FullName)) asked.Add(named);
                    }
                }
                made.Call = StaticCall(type, method, view, made, at);
                staticViewCalls.Add(made);
                changed = true;
            }
        }

        // The types a method's [With] or [Without] name (`[With(typeof(T))]`, `[With<T>]`)
        static List<TypeReference> Filters(MethodDefinition method, string attribute)
        {
            var found = new List<TypeReference>();
            if (!method.HasCustomAttributes) return found;
            foreach (var a in method.CustomAttributes)
            {
                var t = a.AttributeType;
                if (t.Namespace != Space) continue;
                if (t is GenericInstanceType g && g.ElementType.Name == attribute + "`1") found.Add(g.GenericArguments[0]);
                else if (t.Name == attribute && a.ConstructorArguments.Count >= 1 && a.ConstructorArguments[0].Value is TypeReference named) found.Add(named);
            }
            return found;
        }

        // What makes the compiled static method another than the one the facts say: null where it is the same
        string UnlikeStatic(MethodDefinition method, IdentityFacts.StaticView view)
        {
            if (method.ReturnType.MetadataType != MetadataType.Void && !IsPurrTask(method.ReturnType)) return "it returns a value";
            for (var i = 0; i < view.Takes.Count; i++)
            {
                var takes = view.Takes[i];
                var (by, verified, what) = Taken(takes);
                if (verified && what != "component" && what != "singleton")
                    return $"the file says it takes `{takes}`, which this package doesn't know";
                var p = method.Parameters[i];
                var given = p.ParameterType;
                var reference = given is ByReferenceType || given is RequiredModifierType;
                var isIn = reference && (p.IsIn || given is RequiredModifierType);
                if ((by == "") == reference || (by == "in" && !isIn) || (by == "ref" && isIn))
                    return $"its parameter `{p.Name}` is taken {(reference ? (isIn ? "`in`" : "`ref`") : "by value")}, but the file says {(by == "" ? "by value" : "`" + by + "`")}";
                var type = Resolve(Bare(given));
                if (type == null) return $"the type of `{p.Name}` can't be found";
                switch (what)
                {
                case "component":
                case "singleton":
                    if (!type.IsValueType) return $"`{p.Name}` isn't a struct";
                    break;
                case "identity":
                    if (!IsIdentity(type)) return $"`{p.Name}` isn't a simulated class";
                    break;
                case "own":
                    if (!OwnComponent(type)) return $"`{p.Name}` isn't a PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar, PurrCharacterController, PurrCharacterController2D, PurrNavMeshAgent, NavMeshObstacle, NavMeshLink, Tilemap, Grid or PurrAnimator";
                    break;
                case "entity":
                    if (type.FullName != Space + ".Entity") return $"`{p.Name}` isn't an Entity";
                    break;
                default:
                    return $"the file says it takes `{takes}`, which this package doesn't know";
                }
            }
            return null;
        }

        //   internal static void <Purr>StaticView0()                       // [View] static void Show(in Score score, ref Hud hud)
        //   {
        //       Score a0 = IdentityWeave.Single<Score>(); Hud a1 = IdentityWeave.Single<Hud>();
        //       C.Show(in a0, ref a1);
        //       IdentityWeave.SetSingle<Hud>(a1);                          // what it took `ref`, written back
        //   }
        //
        //   internal static void <Purr>StaticView1(IdentityEntities each)  // [View, With(typeof(Burning))] static void Glow(in Spark spark, Enemy enemy, Session s)
        //   {
        //       Session a2 = IdentityWeave.Single<Session>();               // the singletons once
        //       while (each.Next(out var one, out var entity))             // the class's objects (or a component's rows)
        //       {
        //           if (!IdentityWeave.Has<Burning>(entity)) continue;     // [With], [Without], [WithOwnership]
        //           if (!IdentityWeave.TryRead<Spark>(entity, out var a0)) continue;
        //           var a1 = (Enemy)one;                                   // the class gone through; another's is Get<T>(entity)
        //           try { C.Glow(in a0, a1, a2); } catch (Exception x) { IdentityWeave.Threw(x); }
        //       }
        //       ...singletons taken `ref` written back
        //   }
        MethodDefinition StaticCall(TypeDefinition type, MethodDefinition method, IdentityFacts.StaticView view, StaticViewCall made, int n)
        {
            RefersWithin(method);
            var call = new MethodDefinition(StaticViewPrefix + n, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            var body = call.Body;
            var il = body.GetILProcessor();
            var entityType = module.ImportReference(api.GetType(Space + ".Entity"));
            var baseType = module.ImportReference(api.GetType(Base));
            if (view.Each) call.Parameters.Add(new ParameterDefinition("each", ParameterAttributes.None, module.ImportReference(api.GetType(Space + ".IdentityEntities"))));
            var handed = new VariableDefinition[view.Takes.Count];
            string What(int i) => Taken(view.Takes[i]).What;
            bool By(int i) => Taken(view.Takes[i]).By != "";
            bool Confirmed(int i) => Taken(view.Takes[i]).Verified;
            // One that waits isn't run again until it is done: the class keeps its task, or each entity's
            //   if (IdentityWeave.Waits(<Purr>StaticWaits0)) return; ... <Purr>StaticWaits0 = C.Show(a0);
            //   IdentityWeave.Waiting(ref <Purr>StaticWaits1); ... if (IdentityWeave.Waits(<Purr>StaticWaits1, entity)) continue;
            //   ... IdentityWeave.Began(<Purr>StaticWaits1, entity, C.Glow(a0, a1));
            var done = Instruction.Create(OpCodes.Ret);
            FieldDefinition waited = null;
            if (IsPurrTask(method.ReturnType))
            {
                waited = new FieldDefinition(StaticWaitsPrefix + n, FieldAttributes.Private | FieldAttributes.Static,
                    module.ImportReference(view.Each ? (TypeReference)api.GetType(Space + ".IdentityWaits") : method.ReturnType));
                type.Fields.Add(waited);
                if (view.Each)
                {
                    il.Emit(OpCodes.Ldsflda, waited);
                    il.Emit(OpCodes.Call, Api("Waiting", 1));
                }
                else
                {
                    il.Emit(OpCodes.Ldsfld, waited);
                    il.Emit(OpCodes.Call, Api("Waits", 1));
                    il.Emit(OpCodes.Brtrue, done);
                }
            }
            // The singletons, once
            for (var i = 0; i < view.Takes.Count; i++)
            {
                if (What(i) != "singleton") continue;
                var of = module.ImportReference(Bare(method.Parameters[i].ParameterType));
                handed[i] = Variable(body, of);
                il.Emit(OpCodes.Call, Generic(Confirmed(i) ? "SingleVerified" : "Single", 0, of));
                il.Emit(OpCodes.Stloc, handed[i]);
            }
            var end = Instruction.Create(OpCodes.Nop);
            Instruction loop = null;
            VariableDefinition one = null, entity = null;
            if (view.Each)
            {
                one = Variable(body, baseType);
                entity = Variable(body, entityType);
                loop = Instruction.Create(OpCodes.Ldarg_0);
                il.Append(loop);
                il.Emit(OpCodes.Ldloca, one);
                il.Emit(OpCodes.Ldloca, entity);
                il.Emit(OpCodes.Callvirt, module.ImportReference(api.GetType(Space + ".IdentityEntities").Methods.First(m => m.Name == "Next")));
                il.Emit(OpCodes.Brfalse, end);
                foreach (var w in Filters(method, "WithAttribute"))
                {
                    il.Emit(OpCodes.Ldloc, entity);
                    il.Emit(OpCodes.Call, WeaveOn("Has", Space + ".Entity", w));
                    il.Emit(OpCodes.Brfalse, loop);
                }
                foreach (var w in Filters(method, "WithoutAttribute"))
                {
                    il.Emit(OpCodes.Ldloc, entity);
                    il.Emit(OpCodes.Call, WeaveOn("Has", Space + ".Entity", w));
                    il.Emit(OpCodes.Brtrue, loop);
                }
                if (view.Owned != null)
                {
                    il.Emit(OpCodes.Ldloc, entity);
                    il.Emit(OpCodes.Call, Api("Owns", 1));
                    il.Emit(view.Owned == true ? OpCodes.Brfalse : OpCodes.Brtrue, loop);
                }
                if (waited != null)
                {
                    il.Emit(OpCodes.Ldsfld, waited);
                    il.Emit(OpCodes.Ldloc, entity);
                    il.Emit(OpCodes.Call, Api("Waits", 2, Space + ".Entity"));
                    il.Emit(OpCodes.Brtrue, loop);
                }
                for (var i = 0; i < view.Takes.Count; i++)
                {
                    var of = module.ImportReference(Bare(method.Parameters[i].ParameterType));
                    switch (What(i))
                    {
                    case "component":
                        handed[i] = Variable(body, of);
                        il.Emit(OpCodes.Ldloc, entity);
                        il.Emit(OpCodes.Ldloca, handed[i]);
                        il.Emit(OpCodes.Call, Confirmed(i) ? Generic("TryReadVerified", 2, of) : WeaveOn("TryRead", Space + ".Entity", of, 2));
                        il.Emit(OpCodes.Brfalse, loop);
                        break;
                    case "identity":
                        handed[i] = Variable(body, of);
                        if (made.OverClass && of.FullName == made.Over.FullName) // The class gone through: its object
                        {
                            il.Emit(OpCodes.Ldloc, one);
                            il.Emit(OpCodes.Castclass, of);
                        }
                        else // Another class on the entity's object: where it has none, not called
                        {
                            il.Emit(OpCodes.Ldloc, entity);
                            il.Emit(OpCodes.Call, WeaveOn("Get", Space + ".Entity", of));
                        }
                        il.Emit(OpCodes.Stloc, handed[i]);
                        il.Emit(OpCodes.Ldloc, handed[i]);
                        il.Emit(OpCodes.Brfalse, loop);
                        break;
                    case "own":
                        handed[i] = Variable(body, of);
                        il.Emit(OpCodes.Ldloc, one);
                        il.Emit(OpCodes.Ldloc, entity);
                        il.Emit(OpCodes.Call, Generic("OwnAt", 2, of));
                        il.Emit(OpCodes.Stloc, handed[i]);
                        il.Emit(OpCodes.Ldloc, handed[i]);
                        il.Emit(OpCodes.Brfalse, loop);
                        break;
                    }
                }
            }
            // The call, each argument as it is taken; in a loop, what it throws is said and the next entity goes on
            var first = Instruction.Create(OpCodes.Nop);
            il.Append(first);
            if (waited != null && view.Each)
            {
                il.Emit(OpCodes.Ldsfld, waited);
                il.Emit(OpCodes.Ldloc, entity);
            }
            for (var i = 0; i < view.Takes.Count; i++)
            {
                if (What(i) == "entity") il.Emit(By(i) ? OpCodes.Ldloca : OpCodes.Ldloc, entity);
                else il.Emit(By(i) ? OpCodes.Ldloca : OpCodes.Ldloc, handed[i]);
            }
            il.Emit(OpCodes.Call, method);
            if (waited != null && view.Each) il.Emit(OpCodes.Call, Api("Began", 3));
            else if (waited != null) il.Emit(OpCodes.Stsfld, waited);
            if (view.Each)
            {
                il.Emit(OpCodes.Leave, loop);
                var handler = Instruction.Create(OpCodes.Call, Api("Threw", 1));
                il.Append(handler);
                il.Emit(OpCodes.Leave, loop);
                body.ExceptionHandlers.Add(new ExceptionHandler(ExceptionHandlerType.Catch)
                {
                    TryStart = first, TryEnd = handler, HandlerStart = handler, HandlerEnd = end,
                    CatchType = new TypeReference("System", "Exception", module, module.TypeSystem.CoreLibrary),
                });
            }
            il.Append(end);
            // What it took `ref`, written back once
            for (var i = 0; i < view.Takes.Count; i++)
            {
                if (What(i) != "singleton" || Confirmed(i) || Taken(view.Takes[i]).By != "ref") continue;
                il.Emit(OpCodes.Ldloc, handed[i]);
                il.Emit(OpCodes.Call, Generic("SetSingle", 1, handed[i].VariableType));
            }
            il.Append(done);
            type.Methods.Add(call);
            return call;
        }

        // IdentityWeave's generic `name`<of> whose first parameter is `on` (its overloads differ by it)
        MethodReference WeaveOn(string name, string on, TypeReference of, int parameters = 1)
        {
            var found = weave.Methods.First(m => m.Name == name && m.HasGenericParameters && m.Parameters.Count == parameters && m.Parameters[0].ParameterType.FullName == on);
            var made = new GenericInstanceMethod(module.ImportReference(found));
            made.GenericArguments.Add(module.ImportReference(of));
            return made;
        }

        // The calls, for each class the facts name methods of
        void Views()
        {
            StaticViews();
            ViewCalls();
            foreach (var identity in ordered)
            {
                if (identity.Facts == null || identity.Facts.Views.Count == 0) continue;
                int views = 0, heard = 0;
                foreach (var view in identity.Facts.Views)
                {
                    var method = Declared(identity.Type, view);
                    var why = method == null ? $"the compiled class has no `{view.Method}` taking {Count(view.Takes.Count, "parameter")}" : Unlike(method, view);
                    if (why != null)
                    {
                        Say(Codes.Mismatched, true, method ?? identity.Type.Methods.FirstOrDefault(m => m.Name == view.Method), null,
                            $"{identity.Type.Name}.{view.Method} doesn't match Library/Purr/csharp/{module.Assembly.Name.Name}.identities.json: {why}. Reimport a script of {module.Assembly.Name.Name} to compile it again");
                        continue;
                    }
                    var heardEvent = view.Heard ? HeardEventType(method) : null;
                    if (view.Heard && heardEvent == null)
                    {
                        Say(Codes.Mismatched, true, method, null, $"{identity.Type.Name}.{view.Method} has no `[On<T>]` event type");
                        continue;
                    }
                    var made = new ViewCall { Class = identity.Type, Said = view, Method = method, Event = heardEvent != null ? module.ImportReference(heardEvent) : null };
                    made.Call = Call(identity.Type, made, (view.Heard || view.Changed) ? heard++ : views++);
                    viewCalls.Add(made);
                    changed = true;
                }
            }
        }

        static TypeReference HeardEventType(MethodDefinition method)
        {
            if (method.HasCustomAttributes)
                foreach (var a in method.CustomAttributes)
                    if (a.AttributeType is GenericInstanceType g && g.ElementType.Name == "OnAttribute`1" && g.ElementType.Namespace == Space && g.GenericArguments.Count == 1)
                        return g.GenericArguments[0];
            return method.Parameters.Count > 0 ? Bare(method.Parameters[0].ParameterType) : null;
        }

        static bool TakesEventParam(IdentityFacts.View view) =>
            view.Heard && view.Takes.Count > 0 && (view.Takes[0] == "event" || view.Takes[0] == "in event");

        // What a method that waits returns: `async PurrTask Show()`
        static bool IsPurrTask(TypeReference type) => type.Namespace == Space && type.Name == "PurrTask" && !(type is GenericInstanceType);

        // What makes the compiled method another than the one the facts say: null where it is the same
        string Unlike(MethodDefinition method, IdentityFacts.View view)
        {
            if (method.ReturnType.MetadataType != MetadataType.Void && !IsPurrTask(method.ReturnType)) return "it returns a value";
            if (view.Heard)
            {
                var attrEvent = HeardEventType(method);
                if (attrEvent == null) return "it has no `[On<T>]` event type";
                if (attrEvent.FullName.Replace('/', '+') != view.Event) return $"it hears `{attrEvent.FullName}`, but the file says `{view.Event}`";
            }
            for (var i = 0; i < view.Takes.Count; i++)
            {
                var takes = view.Takes[i];
                var (said, verified, what) = Taken(takes);
                var by = said == "in";
                if (said == "ref" || (verified && what != "component" && what != "singleton"))
                    return $"the file says it takes `{takes}`, which this package doesn't know";
                var given = method.Parameters[i].ParameterType;
                if (by != (given is ByReferenceType || given is RequiredModifierType))
                    return $"its parameter `{method.Parameters[i].Name}` is {(by ? "not taken `in`, but the file says it is" : "taken `in`, but the file says it isn't")}";
                var type = Resolve(Bare(given));
                if (type == null) return $"the type of `{method.Parameters[i].Name}` can't be found";
                switch (what)
                {
                case "changed_old":
                case "changed_new":
                    if (!view.Changed) return $"the file says it takes `{takes}`, which only applies to `[OnChanged]`";
                    break;
                case "event":
                    if (i != 0 || type.FullName.Replace('/', '+') != view.Event) return $"it hears `{type.FullName}`, but the file says `{view.Event}`";
                    break;
                case "component":
                case "singleton":
                    if (!type.IsValueType) return $"`{method.Parameters[i].Name}` isn't a struct";
                    break;
                case "identity":
                    if (!IsIdentity(type)) return $"`{method.Parameters[i].Name}` isn't a simulated class";
                    break;
                case "own":
                    if (!OwnComponent(type)) return $"`{method.Parameters[i].Name}` isn't a PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar, PurrCharacterController, PurrCharacterController2D, PurrNavMeshAgent, NavMeshObstacle, NavMeshLink, Tilemap, Grid or PurrAnimator";
                    break;
                case "entity":
                    if (type.FullName != Space + ".Entity") return $"`{method.Parameters[i].Name}` isn't an Entity";
                    break;
                default:
                    return $"the file says it takes `{takes}`, which this package doesn't know";
                }
            }
            return null;
        }

        // A parameter's `takes` in the facts: how it is taken (`in`, `ref`, or "" by value), whether [Verified] (the
        // world the server confirmed), and what it is: `in verified component` is ("in", true, "component")
        static (string By, bool Verified, string What) Taken(string takes)
        {
            var by = "";
            if (takes.StartsWith("in ", StringComparison.Ordinal)) { by = "in"; takes = takes.Substring(3); }
            else if (takes.StartsWith("ref ", StringComparison.Ordinal)) { by = "ref"; takes = takes.Substring(4); }
            var verified = takes.StartsWith("verified ", StringComparison.Ordinal);
            return (by, verified, verified ? takes.Substring(9) : takes);
        }

        // The classes the structs a method is handed refer to: its event, a component, a singleton
        void RefersWithin(MethodDefinition method)
        {
            foreach (var p in method.Parameters)
                if (Bare(p.ParameterType).IsValueType || IsObject(Resolve(Bare(p.ParameterType)))) RefersWithin(Bare(p.ParameterType));
        }

        // The type a parameter holds, without `in`
        static TypeReference Bare(TypeReference type)
        {
            while (type is IModifierType modified) type = modified.ElementType;
            return type is ByReferenceType reference ? reference.ElementType : type;
        }

        MethodDefinition Call(TypeDefinition type, ViewCall view, int n)
        {
            var baseType = module.ImportReference(api.GetType(Base));
            // (The assembly's: the registration, another class, takes its address)
            var call = new MethodDefinition(((view.Said.Heard || view.Said.Changed) ? HeardPrefix : ViewPrefix) + n, MethodAttributes.Assembly | MethodAttributes.Static | MethodAttributes.HideBySig, module.TypeSystem.Void);
            call.Parameters.Add(new ParameterDefinition("one", ParameterAttributes.None, baseType));
            if (view.Said.Heard) call.Parameters.Add(new ParameterDefinition("heard", ParameterAttributes.None, view.Event));
            else if (view.Said.Changed) call.Parameters.Add(new ParameterDefinition("values", ParameterAttributes.None, new ByReferenceType(module.ImportReference(api.GetType(Space + ".ShownValues")))));
            RefersWithin(view.Method);
            var il = call.Body.GetILProcessor();
            var end = Instruction.Create(OpCodes.Ret);
            var entity = module.ImportReference(api.GetType(Base).Properties.First(p => p.Name == "entity").GetMethod);
            var handed = new List<VariableDefinition>();
            var takesEvent = TakesEventParam(view.Said);
            // A [View] that waits isn't run again until it is done: the object keeps its task, for the entity it shows.
            // An [On<T>, Local] that waits is run for each event it hears, and its task is nobody's.
            var waits = IsPurrTask(view.Method.ReturnType);
            FieldDefinition waited = null;
            if (waits && !view.Said.Heard && !view.Said.Changed)
            {
                waited = new FieldDefinition(WaitsPrefix + n, FieldAttributes.Private | FieldAttributes.NotSerialized, module.ImportReference(view.Method.ReturnType));
                type.Fields.Add(waited);
                // if (IdentityWeave.Waits(((C)one).<Purr>Waits0, one)) return;
                il.Emit(OpCodes.Ldarg_0);
                il.Emit(OpCodes.Castclass, type);
                il.Emit(OpCodes.Ldfld, waited);
                il.Emit(OpCodes.Ldarg_0);
                il.Emit(OpCodes.Call, Api("Waits", 2, Base));
                il.Emit(OpCodes.Brtrue, end);
            }
            for (var i = takesEvent ? 1 : 0; i < view.Said.Takes.Count; i++)
            {
                var (_, verified, what) = Taken(view.Said.Takes[i]);
                var of = module.ImportReference(Bare(view.Method.Parameters[i].ParameterType));
                var local = Variable(call.Body, of);
                handed.Add(local);
                switch (what)
                {
                case "changed_old":
                case "changed_new":
                    EmitReadShownValue(il, of, what == "changed_old" ? 0 : 1);
                    il.Emit(OpCodes.Stloc, local);
                    break;
                case "component":
                    // IdentityWeave.TryReadOn<T>(one, out local), or TryReadVerified(one.entity, ...), the confirmed
                    // world's: where the entity has none, the method isn't called
                    il.Emit(OpCodes.Ldarg_0);
                    if (verified) il.Emit(OpCodes.Call, entity);
                    il.Emit(OpCodes.Ldloca, local);
                    il.Emit(OpCodes.Call, Generic(verified ? "TryReadVerified" : "TryReadOn", 2, of));
                    il.Emit(OpCodes.Brfalse, end);
                    break;
                case "singleton":
                    il.Emit(OpCodes.Call, Generic(verified ? "SingleVerified" : "Single", 0, of));
                    il.Emit(OpCodes.Stloc, local);
                    break;
                case "identity":
                    // IdentityWeave.Get<T>(one): another class on its object, where the entity has it
                    il.Emit(OpCodes.Ldarg_0);
                    il.Emit(OpCodes.Call, GetOnComponent(of));
                    il.Emit(OpCodes.Stloc, local);
                    il.Emit(OpCodes.Ldloc, local);
                    il.Emit(OpCodes.Brfalse, end);
                    break;
                case "own":
                    // IdentityWeave.Own<T>(one): the object's own body or animator, kept; where it has none, no call
                    il.Emit(OpCodes.Ldarg_0);
                    il.Emit(OpCodes.Call, Generic("Own", 1, of));
                    il.Emit(OpCodes.Stloc, local);
                    il.Emit(OpCodes.Ldloc, local);
                    il.Emit(OpCodes.Brfalse, end);
                    break;
                default: // "entity"
                    il.Emit(OpCodes.Ldarg_0);
                    il.Emit(OpCodes.Call, entity);
                    il.Emit(OpCodes.Stloc, local);
                    break;
                }
            }
            if (waited != null)
            {
                il.Emit(OpCodes.Ldarg_0);
                il.Emit(OpCodes.Castclass, type);
            }
            // C on = (C)one; on.Show(...): in a local, since IL2CPP writes what a call is made on twice (its null check)
            var on = Variable(call.Body, type);
            il.Emit(OpCodes.Ldarg_0);
            il.Emit(OpCodes.Castclass, type);
            il.Emit(OpCodes.Stloc, on);
            il.Emit(OpCodes.Ldloc, on);
            var next = 0;
            for (var i = 0; i < view.Said.Takes.Count; i++)
            {
                var by = view.Said.Takes[i].StartsWith("in ", StringComparison.Ordinal);
                if (takesEvent && i == 0)
                {
                    if (by) il.Emit(OpCodes.Ldarga_S, call.Parameters[1]);
                    else il.Emit(OpCodes.Ldarg_1);
                }
                else il.Emit(by ? OpCodes.Ldloca : OpCodes.Ldloc, handed[next++]);
            }
            il.Emit(OpCodes.Callvirt, view.Method);
            if (waited != null)
            {
                // ((C)one).<Purr>Waits0 = IdentityWeave.Began(one.Show(...), one);
                il.Emit(OpCodes.Ldarg_0);
                il.Emit(OpCodes.Call, Api("Began", 2));
                il.Emit(OpCodes.Stfld, waited);
            }
            else if (waits) il.Emit(OpCodes.Pop);
            il.Append(end);
            type.Methods.Add(call);
            return call;
        }

        void EmitReadShownValue(ILProcessor il, TypeReference of, int slotIndex)
        {
            var shownValuesType = api.GetType(Space + ".ShownValues");
            MethodReference Reader(string name) =>
                module.ImportReference(shownValuesType.Methods.First(m => m.Name == name && !m.HasGenericParameters && m.Parameters.Count == 1));
            MethodReference GenericReader(string name, TypeReference arg)
            {
                var g = new GenericInstanceMethod(module.ImportReference(shownValuesType.Methods.First(m => m.Name == name && m.HasGenericParameters && m.Parameters.Count == 1)));
                g.GenericArguments.Add(arg);
                return g;
            }
            il.Emit(OpCodes.Ldarg_1);
            il.Emit(slotIndex == 0 ? OpCodes.Ldc_I4_0 : OpCodes.Ldc_I4_1);
            var resolved = Resolve(of);
            if (resolved != null && resolved.IsEnum)
            {
                il.Emit(OpCodes.Call, Reader("Whole"));
                var under = resolved.Fields.FirstOrDefault(f => f.Name == "value__")?.FieldType.MetadataType ?? MetadataType.Int32;
                switch (under)
                {
                case MetadataType.SByte: il.Emit(OpCodes.Conv_I1); break;
                case MetadataType.Byte: il.Emit(OpCodes.Conv_U1); break;
                case MetadataType.Int16: il.Emit(OpCodes.Conv_I2); break;
                case MetadataType.UInt16: il.Emit(OpCodes.Conv_U2); break;
                case MetadataType.UInt32: il.Emit(OpCodes.Conv_U4); break;
                case MetadataType.Int64:
                case MetadataType.UInt64: break;
                default: il.Emit(OpCodes.Conv_I4); break;
                }
                return;
            }
            switch (of.MetadataType)
            {
            case MetadataType.Boolean: il.Emit(OpCodes.Call, Reader("Bool")); return;
            case MetadataType.Char: il.Emit(OpCodes.Call, Reader("Char")); return;
            case MetadataType.Byte: il.Emit(OpCodes.Call, Reader("Byte")); return;
            case MetadataType.SByte: il.Emit(OpCodes.Call, Reader("SByte")); return;
            case MetadataType.Int16: il.Emit(OpCodes.Call, Reader("Short")); return;
            case MetadataType.UInt16: il.Emit(OpCodes.Call, Reader("UShort")); return;
            case MetadataType.Int32: il.Emit(OpCodes.Call, Reader("Int")); return;
            case MetadataType.UInt32: il.Emit(OpCodes.Call, Reader("UInt")); return;
            case MetadataType.Int64: il.Emit(OpCodes.Call, Reader("Long")); return;
            case MetadataType.UInt64: il.Emit(OpCodes.Call, Reader("ULong")); return;
            case MetadataType.Single: il.Emit(OpCodes.Call, Reader("Float")); return;
            case MetadataType.Double: il.Emit(OpCodes.Call, Reader("Double")); return;
            }
            switch (of.FullName)
            {
            case "UnityEngine.Vector2": il.Emit(OpCodes.Call, Reader("Vector2")); return;
            case "UnityEngine.Vector3": il.Emit(OpCodes.Call, Reader("Vector3")); return;
            case "UnityEngine.Vector4": il.Emit(OpCodes.Call, Reader("Vector4")); return;
            case "UnityEngine.Vector2Int": il.Emit(OpCodes.Call, Reader("Vector2Int")); return;
            case "UnityEngine.Vector3Int": il.Emit(OpCodes.Call, Reader("Vector3Int")); return;
            case "UnityEngine.Quaternion": il.Emit(OpCodes.Call, Reader("Quaternion")); return;
            case "UnityEngine.Color": il.Emit(OpCodes.Call, Reader("Color")); return;
            case "Unity.Mathematics.float2": il.Emit(OpCodes.Call, Reader("Float2")); return;
            case "Unity.Mathematics.float3": il.Emit(OpCodes.Call, Reader("Float3")); return;
            case "Unity.Mathematics.float4": il.Emit(OpCodes.Call, Reader("Float4")); return;
            case "Unity.Mathematics.int2": il.Emit(OpCodes.Call, Reader("Int2")); return;
            case "Unity.Mathematics.int3": il.Emit(OpCodes.Call, Reader("Int3")); return;
            case "Unity.Mathematics.quaternion": il.Emit(OpCodes.Call, Reader("Rotation")); return;
            case "PurrNet.Cheetah.Entity": il.Emit(OpCodes.Call, Reader("Entity")); return;
            case "PurrNet.PlayerID": il.Emit(OpCodes.Call, Reader("Player")); return;
            }
            if (resolved != null && IsIdentity(resolved))
            {
                il.Emit(OpCodes.Call, GenericReader("Identity", of));
                return;
            }
            if (resolved != null && IsScriptableObject(resolved))
            {
                il.Emit(OpCodes.Call, GenericReader("Row", of));
                return;
            }
            il.Emit(OpCodes.Call, GenericReader(IsObject(resolved) ? "Held" : "Value", of));
        }

        static bool IsScriptableObject(TypeDefinition type)
        {
            for (var at = type; at != null; at = at.BaseType?.Resolve())
                if (at.FullName == "UnityEngine.ScriptableObject") return true;
            return false;
        }

        // The components with the match's values a view is handed: its body, its 2D body, its wheel, its car, its character, its
        // agent, its animator, and its obstacle, its link, its Tilemap and its Grid, which are Unity's own
        static bool OwnComponent(TypeDefinition type) =>
            IsUnitys(type.FullName) || type.Namespace == Space && (type.Name == "PurrRigidbody" || type.Name == "PurrRigidbody2D" || type.Name == "PurrWheelCollider"
                || type.Name == "PurrCar" || type.Name == "PurrCharacterController" || type.Name == "PurrCharacterController2D" || type.Name == "PurrNavMeshAgent" || type.Name == "PurrAnimator");

        // IdentityWeave.Get<T>(Component)
        MethodReference GetOnComponent(TypeReference of)
        {
            var found = weave.Methods.First(m => m.Name == "Get" && m.HasGenericParameters && m.Parameters.Count == 1 && m.Parameters[0].ParameterType.FullName == "UnityEngine.Component");
            var made = new GenericInstanceMethod(module.ImportReference(found));
            made.GenericArguments.Add(of);
            return made;
        }

        // As the assembly loads, after the classes: IdentityWeave.View(typeof(C), "Show", <Purr>View0),
        // IdentityWeave.Heard<Hit>(typeof(C), "ShowHit", false, <Purr>Heard0), and IdentityWeave.Subscribed<T>()
        // IdentityWeave.Ordered(typeof(C), "Show", 1, "Scout.Aim Scout.ReadPhysics"): a plain view's pass and the plain
        // views it comes after, where it isn't the first pass's with nothing before it
        void SayOrder(ILProcessor il, MethodReference typeOf, TypeReference type, string method, int pass, List<string> after)
        {
            if (pass == 0 && after.Count == 0) return;
            il.Emit(OpCodes.Ldtoken, type);
            il.Emit(OpCodes.Call, typeOf);
            il.Emit(OpCodes.Ldstr, method);
            il.Emit(OpCodes.Ldc_I4, pass);
            il.Emit(OpCodes.Ldstr, string.Join(" ", after));
            il.Emit(OpCodes.Call, Api("Ordered", 4));
        }

        void SayViews(ILProcessor il, MethodReference typeOf)
        {
            if (viewCalls.Count > 0)
            {
                var viewType = api.GetType(Space + ".IdentityView");
                var heardType = api.GetType(Space + ".IdentityHeard`1");
                var changedType = api.GetType(Space + ".IdentityChanged");
                foreach (var view in viewCalls)
                {
                    il.Emit(OpCodes.Ldtoken, view.Class);
                    il.Emit(OpCodes.Call, typeOf);
                    il.Emit(OpCodes.Ldstr, view.Said.Method);
                    if (view.Said.Changed)
                    {
                        il.Emit(OpCodes.Ldstr, view.Said.Event);
                        il.Emit(view.Said.Verified ? OpCodes.Ldc_I4_1 : OpCodes.Ldc_I4_0);
                    }
                    else if (view.Said.Heard)
                    {
                        il.Emit(view.Said.Verified ? OpCodes.Ldc_I4_1 : OpCodes.Ldc_I4_0);
                    }
                    TypeReference delegateType = module.ImportReference(view.Said.Changed ? changedType : viewType);
                    if (view.Said.Heard)
                    {
                        var made = new GenericInstanceType(module.ImportReference(heardType));
                        made.GenericArguments.Add(view.Event);
                        delegateType = made;
                    }
                    var constructor = new MethodReference(".ctor", module.TypeSystem.Void, delegateType) { HasThis = true };
                    constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.Object));
                    constructor.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
                    il.Emit(OpCodes.Ldnull);
                    il.Emit(OpCodes.Ldftn, view.Call);
                    il.Emit(OpCodes.Newobj, constructor);
                    il.Emit(OpCodes.Call, view.Said.Changed ? Api("Changed", 5) : view.Said.Heard ? Generic("Heard", 4, view.Event) : Api("View", 3));
                    if (!view.Said.Heard && !view.Said.Changed) SayOrder(il, typeOf, view.Class, view.Said.Method, view.Said.Pass, view.Said.After);
                }
            }
            if (staticViewCalls.Count > 0)
            {
                // IdentityWeave.StaticView(typeof(C), "Show", <Purr>StaticView0), and one that goes through entities
                // IdentityWeave.StaticViewOver<Spark>(...) (a component's rows) or StaticViewOn<Enemy>(...) (a class's objects)
                MethodReference Constructor(string type)
                {
                    var made = new MethodReference(".ctor", module.TypeSystem.Void, module.ImportReference(api.GetType(Space + "." + type))) { HasThis = true };
                    made.Parameters.Add(new ParameterDefinition(module.TypeSystem.Object));
                    made.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
                    return made;
                }
                var once = Constructor("IdentityStaticView");
                var each = Constructor("IdentityStaticEach");
                foreach (var view in staticViewCalls)
                {
                    il.Emit(OpCodes.Ldtoken, view.Class);
                    il.Emit(OpCodes.Call, typeOf);
                    il.Emit(OpCodes.Ldstr, view.Said.Method);
                    il.Emit(OpCodes.Ldnull);
                    il.Emit(OpCodes.Ldftn, view.Call);
                    il.Emit(OpCodes.Newobj, view.Said.Each ? each : once);
                    il.Emit(OpCodes.Call, view.Said.Each ? Generic(view.OverClass ? "StaticViewOn" : view.OverVerified ? "StaticViewOverVerified" : "StaticViewOver", 3, view.Over) : Api("StaticView", 3));
                    SayOrder(il, typeOf, view.Class, view.Said.Method, view.Said.Pass, view.Said.After);
                }
            }
            if (viewCallsPlayed.Count > 0)
            {
                // IdentityWeave.ViewCall(typeof(Banner), 554991816, Banner.Purr__Called): a static [ViewCall]'s number
                // and what plays it
                var plays = new MethodReference(".ctor", module.TypeSystem.Void, module.ImportReference(api.GetType(Space + ".IdentityViewCalls"))) { HasThis = true };
                plays.Parameters.Add(new ParameterDefinition(module.TypeSystem.Object));
                plays.Parameters.Add(new ParameterDefinition(module.TypeSystem.IntPtr));
                foreach (var call in viewCallsPlayed)
                {
                    il.Emit(OpCodes.Ldtoken, call.Class);
                    il.Emit(OpCodes.Call, typeOf);
                    il.Emit(OpCodes.Ldc_I4, call.Id);
                    il.Emit(OpCodes.Ldnull);
                    il.Emit(OpCodes.Ldftn, call.Plays);
                    il.Emit(OpCodes.Newobj, plays);
                    il.Emit(OpCodes.Call, Api("ViewCall", 3));
                }
            }
            // IdentityWeave.Passes(2): the native passes past the frame's own, which the runtime asks for between plain ones
            if (facts != null && facts.NativePasses > 0)
            {
                il.Emit(OpCodes.Ldc_I4, facts.NativePasses);
                il.Emit(OpCodes.Call, Api("Passes", 1));
            }
            foreach (var ev in subscribedEvents)
            {
                il.Emit(OpCodes.Call, Generic("Subscribed", 0, ev));
            }
        }
    }
}
