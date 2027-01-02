// A simulated class's [View] and [On, Local] methods (the fixture Weaver.Views): plain C# on its object, which the
// post-processor leaves under its own name, scans as any plain code (the fields it reads are stored for it), and
// writes a static call of, said as the assembly loads, that hands it what it takes as the frame has it. Read back,
// and the calls run against the stand-in host.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    static unsafe class Viewed
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-views"), "Weaver.Views");
            Program.Check(facts != null, "the fixture's facts of views are read");
            if (facts == null) return;
            var lamp = facts.ByClass["Views.Lamp"];
            Program.Set(lamp.Views.Select(v => v.Method + ":" + (v.Heard ? v.Event + (v.Verified ? ":verified" : "") : "view") + ":" + string.Join(",", v.Takes).Replace(" ", "_")),
                "Show:view: Glow:view:in_component,singleton,identity,entity ShowHit:Views.Hit:event ShowConfirmed:Views.Hit:verified:in_event Ping:Views.Hit:verified: OnSpawned:PurrNet.Cheetah.Events+Spawned: OnDestroyed:PurrNet.Cheetah.Events+Destroyed:event OnShown:PurrNet.Cheetah.Events+Shown:verified: OnHidden:PurrNet.Cheetah.Events+Hidden:verified:in_event", "the facts' views: each method, its kind, its event and what it takes");
            Program.Same(facts.ByClass["Views.Bell"].Views.Count, 0, "...and a class with none has none");
            Program.Set(facts.StaticViews.Select(v => v.Class + "." + v.Method + ":" + string.Join(",", v.Takes).Replace(" ", "_")),
                "Views.Board.Tally:in_singleton,singleton Views.Board.Lamps:identity,in_component,entity,identity,ref_singleton Views.Board.Seats:in_component Views.Board.Drifts:in_component,in_verified_component,verified_singleton Views.Board.Settles:in_verified_component,entity Views.Board.Bodies:own", "the facts' static views: each its class, its method and what it takes");
            Program.Same(string.Join(",", facts.ByClass["Views.Scale"].Views[0].Takes), "in verified component,verified singleton", "...and a class's [View] what it takes [Verified]");
            var lamps = facts.StaticViews.First(v => v.Method == "Lamps");
            Program.Check(lamps.Each && lamps.Owned == true && string.Join(",", lamps.With) == "Views.Owner" && string.Join(",", lamps.Without) == "Views.Lit" && !facts.StaticViews[0].Each,
                "...whether it runs for each entity, and its filters");
            var seatsSaid = facts.StaticViews.First(v => v.Method == "Seats");
            Program.Check(seatsSaid.Pass == 1 && string.Join(",", lamps.After) == "Views.Board.Tally" && lamps.Pass == 0 && facts.NativePasses == 1,
                "...its pass and the plain views it comes after, and the game's native passes");
            Program.Same(string.Join(" ", facts.ViewCalls.Select(c => c.Class + "." + c.Method + ":" + c.Id + ":" + c.Values + ":" + c.Constant)),
                "Views.Crier.Cry:41001:2:Purr__CallLine0 Views.Crier.Toll:41002:0:Purr__CallLine1", "the facts' static [ViewCall]s: each its class, its method, the number its calls send, how many values, and the constant that holds the number");
            Program.Check(Program.Weave("Weaver.Views", facts, "views", said), "the fixture of views is woven");
            Program.Same(said.Count, 2, "only the two Unity struct lookups in Show are reported" + Program.Told(said));
            foreach (var (lookup, line) in new[] { ("TryGetComponent", 59), ("GetComponent", 60) })
                Program.Check(said.Any(m => !m.Error && m.Code == "PCS0611" && m.File?.EndsWith("Views.cs", StringComparison.Ordinal) == true
                    && m.Line == line && m.Text.Contains("Unity's " + lookup) && m.Text.Contains("entity.TryGetComponent(out Owner")
                    && m.Text.Contains("Match.FindAll<Owner>()")), $"a plain {lookup} of a match struct points at the Entity overload" + Program.Told(said));
            Program.Part("what is said, at a file of the project", () => Placed(facts, said[0].File));
            Program.Part("views, written", Woven);
            Program.Part("views, refused where the record and the class disagree", Disagree);
            Program.Part("views, run", Running);
            Program.Part("bodies and wheels a class's fields name", Bodied);
            Program.Part("[ViewCall]s, refused where the record and the class disagree", CallsDisagree);
            Program.Part("[ViewCall]s, run", CallsRunning);
        }

        // Unity looks a message's file up in the AssetDatabase, which takes a path by the project's folder alone and warns
        // of any other. The symbols name it whole, as `written` is.
        static void Placed(IdentityFacts facts, string written)
        {
            string Said(string project)
            {
                var said = new List<WeaveMessage>();
                Program.Weave("Weaver.Views", facts, null, said, project: project);
                return said[0].File;
            }
            var folder = Path.GetDirectoryName(written);
            var project = Path.GetDirectoryName(folder);
            Program.Check(Path.IsPathRooted(written), "the fixture's symbols name its files whole, as Unity's compile does: " + written);
            Program.Same(Said(project), "Views/Views.cs", "a file of the project is said by its path in it");
            Program.Same(Said(project + Path.DirectorySeparatorChar), "Views/Views.cs", "...where the folder ends with a separator too");
            Program.Same(Said(project.Replace('\\', '/')), "Views/Views.cs", "...and where it is written with '/'");
            Program.Same(Said(Path.Combine(project, "View")), written, "a file outside the project is said whole, in a folder whose name begins as the project's too");
        }

        // ---- What was written ----

        static void Woven()
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "views"));
            resolver.AddSearchDirectory(Program.Here);
            using var views = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "views", "Weaver.Views.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var module = views.MainModule;
            var lamp = module.GetType("Views", "Lamp");
            var bell = module.GetType("Views", "Bell");
            string Called(MethodReference m) => m.DeclaringType.Name + "." + m.Name + (m is GenericInstanceMethod g ? "<" + g.GenericArguments[0].Name + ">" : "");

            // Each keeps its name, which plain C# may call it by; what the simulation runs is renamed as ever
            Program.Set(lamp.Methods.Where(m => !m.IsConstructor && !m.Name.StartsWith(IdentityWeaver.FillName, StringComparison.Ordinal) && !m.Name.StartsWith("<Purr>View", StringComparison.Ordinal) && !m.Name.StartsWith("<Purr>Heard", StringComparison.Ordinal)).Select(m => m.Name),
                "<Purr>Dim Show Glow ShowHit ShowConfirmed Ping OnSpawned OnDestroyed OnShown OnHidden", "a [View] and an [On<T>, Local] keep their names, and a [Simulate] is renamed");

            // The fields a [View] reads are stored for it each frame, as for any plain code of the class's
            var fill = lamp.Methods.FirstOrDefault(m => m.Name == IdentityWeaver.FillName);
            Program.Set(fill == null ? new string[0] : fill.Body.Instructions.Where(i => i.OpCode.Code == Code.Stfld).Select(i => ((FieldReference)i.Operand).Name), "brightness",
                "the field a [View] reads is stored each frame, and the one nothing plain reads isn't");

            // A static call of each, in the class, that hands it what it takes
            var calls = lamp.Methods.Where(m => m.Name.StartsWith("<Purr>View", StringComparison.Ordinal) || m.Name.StartsWith("<Purr>Heard", StringComparison.Ordinal)).ToList();
            Program.Set(calls.Select(m => m.Name), "<Purr>View0 <Purr>View1 <Purr>Heard0 <Purr>Heard1 <Purr>Heard2 <Purr>Heard3 <Purr>Heard4 <Purr>Heard5 <Purr>Heard6", "a call of each is written into the class");
            Program.Check(calls.All(m => m.IsStatic && m.IsAssembly && m.Parameters.Count > 0 && m.Parameters[0].ParameterType.Name == "SimulatedIdentity"), "...each static and the assembly's, handed the object");
            MethodDefinition Call(string name) => calls.First(m => m.Name == name);
            List<string> Made(MethodDefinition m) => m.Body.Instructions.Where(i => i.OpCode.Code == Code.Call || i.OpCode.Code == Code.Callvirt).Select(i => Called((MethodReference)i.Operand)).ToList();
            Program.Same(string.Join(" ", Made(Call("<Purr>View0"))), "Lamp.Show", "a [View] that takes nothing is called as it is");
            Program.Same(string.Join(" ", Made(Call("<Purr>View1"))), "IdentityWeave.TryReadOn<Owner> IdentityWeave.Single<Clock> IdentityWeave.Get<Bell> SimulatedIdentity.get_entity Lamp.Glow",
                "...and one that takes a component of the entity's, a singleton, another class on its object and the entity, in its order");
            var glow = Call("<Purr>View1").Body.Instructions;
            Program.Check(glow.Any(i => i.OpCode.Code == Code.Ldloca && i.Next.OpCode.Code == Code.Ldloc), "...the component `in`, by its address, and the singleton by value");
            Program.Same(glow.Count(i => i.OpCode.Code == Code.Brfalse), 2, "...and not called where the entity has no such component, or its object no such class");
            Program.Check(glow.Any(i => i.OpCode.Code == Code.Castclass && ((TypeReference)i.Operand).Name == "Lamp"), "...on the object as its class");
            // The object's own body, as a [Simulate] is handed it: found by IdentityWeave.Own, and no call where there is none
            var speed = module.GetType("Views", "Gauge").Methods.First(m => m.Name == "<Purr>View0");
            Program.Same(string.Join(" ", Made(speed)), "IdentityWeave.Own<PurrRigidbody> Gauge.Speed", "a [View] handed its object's PurrRigidbody asks IdentityWeave.Own for it");
            Program.Same(speed.Body.Instructions.Count(i => i.OpCode.Code == Code.Brfalse), 1, "...and isn't called where the object has none");
            // ...and the wheel it is, which the editor adds with a class whose code needs one
            var tread = module.GetType("Views", "Tread");
            Program.Same(string.Join(" ", Made(tread.Methods.First(m => m.Name == "<Purr>View0"))), "IdentityWeave.Own<PurrWheelCollider> Tread.Rolls", "a [View] handed its object's PurrWheelCollider asks for it the same");
            Program.Check(tread.CustomAttributes.Any(a => a.AttributeType.Name == "RequireComponent" && ((TypeReference)a.ConstructorArguments[0].Value).FullName == "PurrNet.Cheetah.PurrWheelCollider"), "Tread requires a PurrWheelCollider");
            // A field that only a line of the simulation gives the object's own body or wheel (the facts' "own"): plain C#
            // that reads it is handed the object's, and the simulated line is left as compiled
            var mine = tread.Methods.First(m => m.Name == "get_Mine");
            Program.Same(string.Join(" ", Made(mine)), "IdentityWeave.Own<PurrWheelCollider>", "plain C# that reads a field the class keeps its own wheel in is handed the object's");
            Program.Check(mine.Body.Instructions.All(i => i.OpCode.Code != Code.Ldfld), "...and doesn't read the field, which nothing fills");
            Program.Check(tread.Methods.First(m => m.Name.EndsWith("Keep", StringComparison.Ordinal)).Body.Instructions.Any(i => i.OpCode.Code == Code.Stfld), "...and the simulated line that gives it is as compiled");
            // ...and the match's character
            var stride = module.GetType("Views", "Stride");
            Program.Same(Made(stride.Methods.First(m => m.Name == "<Purr>View0"))[0], "IdentityWeave.Own<PurrCharacterController>", "a [View] handed its object's PurrCharacterController asks for it the same");
            Program.Check(stride.CustomAttributes.Any(a => a.AttributeType.Name == "RequireComponent" && ((TypeReference)a.ConstructorArguments[0].Value).FullName == "PurrNet.Cheetah.PurrCharacterController"), "Stride requires a PurrCharacterController");
            // ...and the match's car
            var needle = module.GetType("Views", "Needle");
            Program.Same(string.Join(" ", Made(needle.Methods.First(m => m.Name == "<Purr>View0"))), "IdentityWeave.Own<PurrCar> Needle.Turns", "a [View] handed its object's PurrCar asks for it the same");
            Program.Check(needle.CustomAttributes.Any(a => a.AttributeType.Name == "RequireComponent" && ((TypeReference)a.ConstructorArguments[0].Value).FullName == "PurrNet.Cheetah.PurrCar"), "Needle requires a PurrCar");
            // ...and its 2D character
            var dash = module.GetType("Views", "Dash");
            Program.Same(string.Join(" ", Made(dash.Methods.First(m => m.Name == "<Purr>View0"))), "IdentityWeave.Own<PurrCharacterController2D> Dash.Runs", "a [View] handed its object's PurrCharacterController2D asks for it the same");
            Program.Check(dash.CustomAttributes.Any(a => a.AttributeType.Name == "RequireComponent" && ((TypeReference)a.ConstructorArguments[0].Value).FullName == "PurrNet.Cheetah.PurrCharacterController2D"), "Dash requires a PurrCharacterController2D");
            // A static [View]: it keeps its name, and a call in its class hands it the singletons it takes
            var board = module.GetType("Views", "Board");
            Program.Set(board.Methods.Select(m => m.Name), "Tally Lamps Mark Seats Drifts Settles Bodies <Purr>StaticView0 <Purr>StaticView1 <Purr>StaticView2 <Purr>StaticView3 <Purr>StaticView4 <Purr>StaticView5", "a static [View] keeps its name, and a call of it is written into its class");
            // What the server confirmed ([Verified]): the confirmed packet's, asked as the frame's is
            var drifts = Made(board.Methods.First(m => m.Name == "<Purr>StaticView3"));
            Program.Check(drifts.Contains("IdentityWeave.TryRead<Owner>") && drifts.Contains("IdentityWeave.TryReadVerified<Owner>") && drifts.IndexOf("IdentityWeave.SingleVerified<Clock>") < drifts.IndexOf("IdentityEntities.Next"),
                "a static [View] reads a [Verified] component from the confirmed world beside the frame's, and its [Verified] singleton once");
            Program.Same(string.Join(" ", Made(module.GetType("Views", "Scale").Methods.First(m => m.Name == "<Purr>View0"))), "SimulatedIdentity.get_entity IdentityWeave.TryReadVerified<Owner> IdentityWeave.SingleVerified<Clock> Scale.Steady",
                "...and so does a class's [View]");
            var tally = board.Methods.First(m => m.Name == "<Purr>StaticView0");
            Program.Check(tally.IsStatic && tally.IsAssembly && tally.Parameters.Count == 0, "...static, the assembly's, and handed nothing");
            Program.Same(string.Join(" ", Made(tally)), "IdentityWeave.Single<Clock> IdentityWeave.Single<Clock> Board.Tally", "...which asks for each singleton it takes, in its order");
            Program.Check(tally.Body.Instructions.Any(i => i.OpCode.Code == Code.Ldloca && i.Next.OpCode.Code == Code.Ldloc), "...the one taken `in` by its address, the other by value");
            var each = board.Methods.First(m => m.Name == "<Purr>StaticView1");
            Program.Check(each.IsStatic && each.Parameters.Count == 1 && each.Parameters[0].ParameterType.Name == "IdentityEntities", "one for each entity is handed the entities it goes through");
            var made = Made(each).ToList();
            Program.Check(made.Contains("IdentityEntities.Next") && made.Contains("IdentityWeave.Has<Owner>") && made.Contains("IdentityWeave.Has<Lit>") && made.Contains("IdentityWeave.Owns")
                && made.Contains("IdentityWeave.TryRead<Owner>") && made.Contains("IdentityWeave.Get<Bell>") && made.Contains("Board.Lamps"), "...asks its filters, ownership, its component and the other class, for each");
            Program.Check(made.IndexOf("IdentityWeave.Single<Panel>") < made.IndexOf("IdentityEntities.Next") && made.LastIndexOf("IdentityWeave.SetSingle<Panel>") > made.LastIndexOf("Board.Lamps"),
                "...reads its singleton before the entities and writes the `ref` one back after them");
            Program.Check(each.Body.ExceptionHandlers.Count == 1 && each.Body.ExceptionHandlers[0].HandlerType == ExceptionHandlerType.Catch && made.Contains("IdentityWeave.Threw"),
                "...and catches what one entity's call throws, so the next goes on");
            Program.Same(Call("<Purr>Heard0").Parameters[1].ParameterType.Name, "Hit", "an [On, Local] is handed its event");
            Program.Check(Call("<Purr>Heard0").Body.Instructions.Any(i => i.OpCode.Code == Code.Ldarg_1), "...by value");
            Program.Check(Call("<Purr>Heard1").Body.Instructions.Any(i => i.OpCode.Code == Code.Ldarga_S), "...or by its address, where it takes it `in`");

            // Said as the assembly loads, after the classes
            var register = module.GetType(IdentityWeaver.WovenSpace, IdentityWeaver.WovenType).Methods.First(m => m.Name == IdentityWeaver.WovenMethod);
            var code = register.Body.Instructions.ToList();
            var said = code.Where(i => i.OpCode.Code == Code.Call).Select(i => Called((MethodReference)i.Operand)).Where(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal)).ToList();
            Program.Same(string.Join(" ", said.Where(c => !c.StartsWith("IdentityWeave.Class<", StringComparison.Ordinal) && !c.StartsWith("IdentityWeave.Subscribed<", StringComparison.Ordinal))),
                "IdentityWeave.Locals<Convoy> IdentityWeave.Locals<Convoy> IdentityWeave.View IdentityWeave.Heard<Struck> IdentityWeave.View IdentityWeave.View IdentityWeave.View IdentityWeave.View IdentityWeave.View IdentityWeave.View IdentityWeave.Heard<Hit> IdentityWeave.Heard<Hit> IdentityWeave.Heard<Hit> IdentityWeave.Heard<Spawned> IdentityWeave.Heard<Destroyed> IdentityWeave.Heard<Shown> IdentityWeave.Heard<Hidden> IdentityWeave.View IdentityWeave.View IdentityWeave.StaticView IdentityWeave.StaticViewOn<Lamp> IdentityWeave.Ordered IdentityWeave.StaticViewOver<Owner> IdentityWeave.Ordered IdentityWeave.StaticViewOver<Owner> IdentityWeave.StaticViewOverVerified<Owner> IdentityWeave.StaticViewOver<PurrRigidbody> IdentityWeave.ViewCall IdentityWeave.ViewCall IdentityWeave.Passes IdentityWeave.Asks IdentityWeave.Asks IdentityWeave.Asks IdentityWeave.Writes",
                "each is said to the runtime: the Convoy's [Local] field, sent and let go, and its [View], the Ringer's [On<T>, Local], the Lamp's two [View]s, three [On<T>, Local]s and four lifecycle [On<Events.*>, Local]s, the Gauge's [View], the Tread's, the Stride's, the Needle's and the Dash's, the Board's static [View]s: once a frame, over the Lamps' objects, over the Owners' rows; the Crier's two static [ViewCall]s; the classes those take, which the runtime then keeps; and the one whose [Local] field a [View] writes");
            Program.Set(said.Where(c => c.StartsWith("IdentityWeave.Subscribed<", StringComparison.Ordinal)),
                "IdentityWeave.Subscribed<Hit> IdentityWeave.Subscribed<PlayerJoined> IdentityWeave.Subscribed<Spawned> IdentityWeave.Subscribed<Destroyed>",
                "plain-C# Subscribe<T> calls emit IdentityWeave.Subscribed<T>() registrations for IL2CPP/AOT");
            Program.Set(code.Where(i => i.OpCode.Code == Code.Call && ((MethodReference)i.Operand).Name == "Asks").Select(i => ((TypeReference)i.Previous.Previous.Operand).Name),
                "Bell Lamp Gong", "a class that a struct refers to, however deep, is asked for where a method is handed the struct");
            Program.Check(said.FindLastIndex(c => c.StartsWith("IdentityWeave.Class<", StringComparison.Ordinal)) < said.IndexOf("IdentityWeave.View"), "...after the classes");
            Program.Same(string.Join(" ", code.Where(i => i.OpCode.Code == Code.Ldstr && i.Previous?.Previous != null && i.Previous.OpCode.Code == Code.Call && ((MethodReference)i.Previous.Operand).Name == "GetTypeFromHandle"
                                                         && i.Previous.Previous.Operand is TypeReference t && t.Name == "Lamp").Select(i => (string)i.Operand)),
                "Show Glow ShowHit ShowConfirmed Ping OnSpawned OnDestroyed OnShown OnHidden", "...each by its name");
            Program.Same(string.Join(" ", code.Where(i => i.OpCode.Code == Code.Ldftn && (((MethodReference)i.Operand).Name.StartsWith("<Purr>View", StringComparison.Ordinal) || ((MethodReference)i.Operand).Name.StartsWith("<Purr>Heard", StringComparison.Ordinal)))
                .Select(i => i.Previous.Previous.OpCode.Code == Code.Ldc_I4_1 ? "verified" : i.Previous.Previous.OpCode.Code == Code.Ldc_I4_0 ? "heard" : "view")),
                "view heard view view view view view view heard verified verified heard heard verified verified view view", "...an [On<T>, Local] with whether it waits for the server to confirm the tick");
            // A class whose object has plain code the frame goes through: the Lamp, whose [View]s read its fields
            Instruction ClassOf(TypeDefinition type) => code.First(i => i.OpCode.Code == Code.Call && i.Operand is GenericInstanceMethod g && g.Name == "Class" && g.GenericArguments[0].Name == type.Name);
            Program.Same(ClassOf(lamp).Previous.OpCode.Code, Code.Ldc_I4_1, "the class of a [View] is one the frame goes through");
            Program.Same(ClassOf(bell).Previous.OpCode.Code, Code.Ldc_I4_0, "...and one with no plain code isn't");

            // A [ViewCall]: the simulated `Blow` names `Sound`, which is this machine's plain C# all the same. It
            // keeps its name, and the frame stores the field it reads (and not the one only the simulation does)
            var horn = module.GetType("Views", "Horn");
            Program.Set(horn.Methods.Where(m => !m.IsConstructor && !m.Name.StartsWith(IdentityWeaver.FillName, StringComparison.Ordinal)).Select(m => m.Name),
                "<Purr>Blow <Blow>b__3_0 Ring Sound Purr__Once0 Purr__Once1 Purr__Play PurrNet.Cheetah.IShownOnce.PurrPlay", "a [ViewCall] a simulated method calls keeps its name, and the simulated method is renamed");
            var hornFill = horn.Methods.FirstOrDefault(m => m.Name == IdentityWeaver.FillName);
            Program.Set(hornFill == null ? new string[0] : hornFill.Body.Instructions.Where(i => i.OpCode.Code == Code.Stfld).Select(i => ((FieldReference)i.Operand).Name), "pitch bell",
                "...the field it reads is stored each frame, as for any plain code of the class's, and the one a helper reads that only a View's lambda calls");
            Program.Same(ClassOf(horn).Previous.OpCode.Code, Code.Ldc_I4_1, "...and its class is one the frame goes through");
            // A static one: its number and what plays it, said as the assembly loads
            var crier = module.GetType("Views", "Crier");
            Program.Set(crier.Methods.Where(m => !m.IsConstructor).Select(m => m.Name), "Cry Toll Purr__Called", "a static [ViewCall]'s class is left as compiled");
            var sayCalls = code.Where(i => i.OpCode.Code == Code.Call && ((MethodReference)i.Operand).Name == "ViewCall").ToList();
            Program.Same(string.Join(" ", sayCalls.Select(i => ((TypeReference)i.Previous.Previous.Previous.Previous.Previous.Previous.Operand).Name + ":" + (int)i.Previous.Previous.Previous.Previous.Operand + ":" + Called((MethodReference)i.Previous.Previous.Operand))),
                "Crier:41001:Crier.Purr__Called Crier:41002:Crier.Purr__Called", "...each with its class, its number and the class's `Purr__Called`");
        }

        // ---- A record that isn't the class's ----

        static void Disagree()
        {
            string Refused(Action<IdentityFacts.Identity> change)
            {
                var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-views"), "Weaver.Views");
                change(facts.ByClass["Views.Lamp"]);
                var said = new List<WeaveMessage>();
                Program.Weave("Weaver.Views", facts, null, said);
                return string.Join("\n", said.Where(m => m.Error).Select(m => m.Text));
            }
            var gone = Refused(l => l.Views.Add(new IdentityFacts.View { Method = "Flash" }));
            Program.Check(gone.StartsWith("Lamp.Flash doesn't match Library/Purr/csharp/Weaver.Views.identities.json: the compiled class has no `Flash` taking 0 parameters", StringComparison.Ordinal) && gone.Contains("Reimport"),
                "a view the record has and the class hasn't is refused, with what to do: " + gone);
            var by = Refused(l => l.Views[1].Takes[0] = "component");
            Program.Check(by.Contains("its parameter `owner` is taken `in`, but the file says it isn't"), "...one taken otherwise: " + by);
            var heard = Refused(l => l.Views[2].Event = "Views.Owner");
            Program.Check(heard.Contains("it hears `Views.Hit`, but the file says `Views.Owner`"), "...one that hears another event: " + heard);
            var what = Refused(l => l.Views[1].Takes[2] = "component");
            Program.Check(what.Contains("`bell` isn't a struct"), "...one handed another kind of thing: " + what);
        }

        // ---- [ViewCall]s ----

        static void CallsDisagree()
        {
            string Refused(Action<IdentityFacts> change)
            {
                var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-views"), "Weaver.Views");
                change(facts);
                var said = new List<WeaveMessage>();
                Program.Weave("Weaver.Views", facts, null, said);
                return string.Join("\n", said.Where(m => m.Error).Select(m => m.Text));
            }
            var other = Refused(f => f.ViewCalls[0].Id = 5);
            Program.Check(other.StartsWith("The [ViewCall] Crier.Cry doesn't match Library/Purr/csharp/Weaver.Views.identities.json: the game sends 5 for it, but the compiled class plays 41001", StringComparison.Ordinal) && other.Contains("Reimport"),
                "a static [ViewCall] whose number the class has otherwise is refused, with what to do: " + other);
            var fewer = Refused(f => f.ViewCalls[0].Values = 3);
            Program.Check(fewer.Contains("the compiled class has no static `Cry` taking 3 values"), "...one the class takes other values for: " + fewer);
            var unnamed = Refused(f => f.ViewCalls[1].Constant = "Purr__CallLine7");
            Program.Check(unnamed.Contains("the compiled class has no number `Purr__CallLine7`"), "...one whose number the class hasn't: " + unnamed);
            var gone = Refused(f => f.ViewCalls[0].Class = "Views.Shouter");
            Program.Check(gone.Contains("the compiled assembly has no class `Views.Shouter`"), "...one of a class the assembly hasn't: " + gone);
            var more = Refused(f => f.ViewCalls.RemoveAt(1));
            Program.Check(more.Contains("Crier's [ViewCall]s don't match") && more.Contains("the compiled class has `Purr__CallLine1`, which isn't in the file"), "...and one the class has and the record hasn't: " + more);
        }

        static void CallsRunning()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "views"));
            var views = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "views", "Weaver.Views.dll"));
            var crier = views.GetType("Views.Crier", true);
            object Heard(string name) => crier.GetField(name).GetValue(null);
            var register = views.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any);
            register.Invoke(null, null);
            int count = Sim.IdentityWeave.ViewCalls.Count;
            Sim.IdentityWeave.ViewCalls.TryGetValue(41001, out var first);
            register.Invoke(null, null); // A Play with the last one's statics kept says them again
            Program.Check(Sim.IdentityWeave.ViewCalls.Count == count && ReferenceEquals(Sim.IdentityWeave.ViewCalls[41001], first), "each static [ViewCall] is said as the assembly loads, once however often it loads");
            Sim.IdentityWeave.ViewCalls.TryGetValue(41001, out var cry);
            Sim.IdentityWeave.ViewCalls.TryGetValue(41002, out var toll);
            Program.Check(cry != null && toll != null && cry.Method.DeclaringType == crier && cry.Method.Name == "Purr__Called",
                "...by the number its calls send, with its class's `Purr__Called`");
            if (cry == null || toll == null) return;

            // A made event as the game sends one: `Entity self; int line;` and the values, each where C puts it
            var bytes = (byte*)Marshal.AllocHGlobal(32);
            try
            {
                for (var i = 0; i < 32; i++) bytes[i] = 0;
                *(int*)(bytes + 16) = 41001;
                *(int*)(bytes + 20) = 9;
                *(float*)(bytes + 24) = 2.5f;
                var values = new Sim.ShownValues((IntPtr)bytes, new[] { 20, 24 });
                Program.Check(cry(41001, ref values), "a static [ViewCall]'s number is played by its class");
                Program.Check((int)Heard("Cries") == 1 && (int)Heard("Loud") == 9 && (float)Heard("Far") == 2.5f, "...the method run, handed the values the call sent");
                var none = new Sim.ShownValues((IntPtr)bytes, new int[0]);
                Program.Check(toll(41002, ref none) && (int)Heard("Tolls") == 1, "...and one that takes none");
                Program.Check(!cry(7, ref none) && (int)Heard("Cries") == 1, "a number the class hasn't is played by nothing");
                // Text: the event has the packet's place of it, which the runner's reader turns into the words
                *(long*)(bytes + 24) = 7;
                var worded = new Sim.ShownValues((IntPtr)bytes, new[] { 24 }, place => place == 7 ? "well met" : null);
                Program.Check(worded.Text(0) == "well met", "a made event's text is read by its place in the frame's packet");
                *(long*)(bytes + 24) = 8;
                Program.Check(worded.Text(0) == "" && new Sim.ShownValues((IntPtr)bytes, new[] { 24 }).Text(0) == "", "...and is empty for a place with none, and with no packet");
                *(float*)(bytes + 24) = 2.5f;
                *(int*)(bytes + 28) = 0;

                // An object's: played as a View's line is, through the class's IShownOnce, on the object
                var hornType = views.GetType("Views.Horn", true);
                var horn = (Sim.SimulatedIdentity)Activator.CreateInstance(hornType);
                hornType.GetField("pitch").SetValue(horn, 3);
                *(int*)(bytes + 20) = 4;
                var handed = new Sim.ShownValues((IntPtr)bytes, new[] { 20 });
                Program.Check(((Sim.IShownOnce)horn).PurrPlay(41000, ref handed) && (int)Heard("Sounds") == 4 && (int)Heard("Pitch") == 3, "an object's [ViewCall] is played on the object, handed the value and reading its fields");
                Program.Check(!((Sim.IShownOnce)horn).PurrPlay(41001, ref handed), "...and a static one's number is no line of an object's");
                hornType.GetField("bell").SetValue(horn, 6);
                Program.Check(((Sim.IShownOnce)horn).PurrPlay(41003, ref handed) && (int)Heard("Rung") == 6, "a View's line calls the class's helper, which reads the object's field");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
            }
        }

        // ---- The bodies, wheels, animators and character controllers fields name ----

        // Convoy's fields name other objects' PurrRigidbody, PurrRigidbody2D and PurrWheelCollider, alone, in a list, in a struct
        // and in a list of structs, and their PurrAnimator, PurrCharacterController and Unity's CharacterController. A fill that kept the Inspector's would leave each as the object was made with; one the
        // match named since, or let go, is what plain C# reads, and what it sends back is the entity
        static void Bodied()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "views"));
            var views = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "views", "Weaver.Views.dll"));
            var type = views.GetType("Views.Convoy", true);
            var axleType = views.GetType("Views.Axle", true);
            views.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
            var convoy = Sim.IdentityWeave.Classes[type];
            Program.Set(convoy.Fields.Zip(convoy.Kinds, (field, kind) => field + "/" + kind),
                "towed/4 flat/4 loaded/4 rider/4 walker/4 climber/4 chased/4 wheels/20 axles/23 axles[].left/4 axles[].motor/0 steering.left/4 steering.motor/0", "each is a reference (4), a list of them (16 + 4) or a struct's; not the one only plain C# uses");
            Program.Set((convoy.Sent ?? new string[0]).Zip(convoy.SentKinds ?? new int[0], (field, kind) => field + "/" + kind), "aimed/36", "a [Local] one the simulation reads is sent as a reference");
            Program.Check(!Sim.IdentityWeave.Asked.Any(t => t.Name.StartsWith("Purr", StringComparison.Ordinal)), "the runtime isn't asked to follow a body's class, which is no simulated class");

            using var host = new Host();
            host.Types.Add(new Laid("Views.Convoy", "component", 152, "Views.Convoy.local").With("axles", 0, 8, "list", "Views.Axle", 20).With("wheels", 8, 8, "list", null, 16)
                .With("steering", 16, 20, "struct", "Views.Axle").With("towed", 36, 16, "entity").With("flat", 52, 16, "entity").With("loaded", 68, 16, "entity")
                .With("rider", 84, 16, "entity").With("walker", 100, 16, "entity").With("climber", 116, 16, "entity").With("chased", 132, 16, "entity"));
            host.Types.Add(new Laid("Views.Convoy.local", "local", 24).With("aimed", 8, 16, "entity"));
            host.Types.Add(new Laid("Views.Axle", "struct", 20).With("motor", 0, 1, "bool").With("left", 4, 16, "entity"));
            host.Types.Add(new Laid("Views.Convoy_Hitch", "command", 48).With("with", 0, 8, "list", null, 16).With("body", 8, 16, "entity").With("axle", 24, 20, "struct", "Views.Axle"));
            host.Components[type] = "Views.Convoy";
            var one = (Sim.SimulatedIdentity)Activator.CreateInstance(type);
            object Got(string field) => type.GetField(field).GetValue(one);
            object Left(object axle) => axleType.GetField("left").GetValue(axle);
            var body = new Sim.PurrRigidbody();
            var flat = new Sim.PurrRigidbody2D();
            var front = new Sim.PurrWheelCollider();
            var rear = new Sim.PurrWheelCollider();
            var rider = new Sim.PurrAnimator();
            var walker = new Sim.PurrCharacterController();
            var climber = new UnityEngine.CharacterController();
            Sim.Entity car = new Sim.Entity(1, 9), sledge = new Sim.Entity(2, 9), at = new Sim.Entity(3, 9), behind = new Sim.Entity(4, 9), gone = new Sim.Entity(5, 9);
            Sim.Entity model = new Sim.Entity(6, 9), foot = new Sim.Entity(7, 9), ledge = new Sim.Entity(8, 9);
            host.BodiesOn[car] = body;
            host.BodiesOn[sledge] = flat;
            host.BodiesOn[at] = front;
            host.BodiesOn[behind] = rear;
            host.BodiesOn[model] = rider;
            host.BodiesOn[foot] = walker;
            host.BodiesOn[ledge] = climber;
            var chased = new Sim.PurrCar();
            var ahead = new Sim.Entity(9, 9);
            host.BodiesOn[ahead] = chased;
            host.Wheels[front] = new Sim.IdentityWheel { Grounded = true };
            var laid = host.Named("Views.Convoy");
            var axle = host.Named("Views.Axle");
            var row = (byte*)Marshal.AllocHGlobal(256);
            Sim.IdentityHost.Current = host;
            host.Generation++;
            try
            {
                new Span<byte>(row, 256).Clear();
                void Name(int offset, Sim.Entity entity) => *(Sim.Entity*)(row + offset) = entity;
                byte* wheels = row + 160, axles = row + 208;
                Name(laid.At("towed"), car);
                Name(laid.At("flat"), sledge);
                Name(laid.At("loaded"), at);
                Name(laid.At("rider"), model);
                Name(laid.At("walker"), foot);
                Name(laid.At("climber"), ledge);
                Name(laid.At("chased"), ahead);
                Name(laid.At("steering") + axle.At("left"), behind);
                *(int*)(row + laid.At("wheels")) = 1;
                *(int*)(row + laid.At("axles")) = 2;
                *(Sim.Entity*)wheels = at;
                *(Sim.Entity*)(wheels + 16) = gone;
                *(Sim.Entity*)(wheels + 32) = behind;
                *(Sim.Entity*)(axles + axle.At("left")) = behind;
                axles[axle.At("motor")] = 1;
                host.Lists[1] = ((IntPtr)wheels, 48);
                host.Lists[2] = ((IntPtr)axles, 20);
                var spare = new Sim.PurrWheelCollider();
                type.GetField("spare").SetValue(one, spare);
                convoy.Resolve(host, new HashSet<(Type, string)>(), new HashSet<Type>(), new HashSet<Type> { type });
                Program.Check(host.Said.Count == 0, "the running game's entities fit them" + string.Join("\n", host.Said));
                Program.Check(convoy.FillsOthers, "a frame in which another object came to show an entity goes through the class again");
                convoy.Room(1);
                convoy.Shown[0] = one;
                convoy.Count = 1;
                convoy.Rows[0] = (IntPtr)row;
                convoy.Fill();
                Program.Check(ReferenceEquals(Got("towed"), body) && ReferenceEquals(Got("flat"), flat) && ReferenceEquals(Got("loaded"), front), "a field is the component on the object showing its entity");
                Program.Check(ReferenceEquals(Got("rider"), rider) && ReferenceEquals(Got("walker"), walker) && ReferenceEquals(Got("climber"), climber) && ReferenceEquals(Got("chased"), chased), "...another object's animator, character controllers and car too");
                var listed = (List<Sim.PurrWheelCollider>)Got("wheels");
                Program.Check(listed.Count == 3 && ReferenceEquals(listed[0], front) && ReferenceEquals(listed[1], null) && ReferenceEquals(listed[2], rear), "...a list's each, null for an entity nothing shows");
                Program.Check(ReferenceEquals(Left(Got("steering")), rear), "...a struct's");
                var first = ((System.Collections.IList)Got("axles"))[0];
                Program.Check(ReferenceEquals(Left(first), rear) && (bool)axleType.GetField("motor").GetValue(first), "...and a list of structs'");
                Program.Check(ReferenceEquals(Got("spare"), spare), "one only plain C# uses is left as the Inspector set it");
                Sim.IdentityWeave.Views.First(v => v.Class == type).Call(one);
                Program.Same((int)Got("seen"), 12, "a [View] reads each, and the wheel's own values through it");
                host.Said.Clear();
                Program.Check(ReferenceEquals(Got("aimed"), body) && one.wrote == 1, "...and writes a [Local] one");
                var fill = 0L;
                for (var i = 0; i < 16; i++) convoy.Fill();
                fill = GC.GetAllocatedBytesForCurrentThread();
                for (var i = 0; i < 100; i++) convoy.Fill();
                Program.Same(GC.GetAllocatedBytesForCurrentThread() - fill, 0L, "a fill of them allocates nothing");

                // The match names another, and lets one go
                Name(laid.At("loaded"), behind);
                Name(laid.At("towed"), default);
                convoy.Fill();
                Program.Check(ReferenceEquals(Got("loaded"), rear) && Got("towed") == null, "a field follows the match's, to another wheel and to none");

                // Sent as the entity: a [Local] field, then a command's body, list and struct
                var bytes = stackalloc byte[24];
                convoy.Put(one, (IntPtr)bytes, 1);
                Program.Check(*(Sim.Entity*)(bytes + 8) == car, "a [Local] body is written as its entity");
                type.GetField("aimed").SetValue(one, null);
                convoy.Put(one, (IntPtr)bytes, 1);
                Program.Check(*(Sim.Entity*)(bytes + 8) == default, "...and null as none");
                one.shown = new Sim.Entity(7, 7);
                var driven = Activator.CreateInstance(axleType);
                axleType.GetField("left").SetValue(driven, front);
                type.GetMethod("Hitch").Invoke(one, new object[] { body, new List<Sim.PurrWheelCollider> { rear, null, front }, driven, default(PurrNet.PlayerID) });
                var hitch = host.Named("Views.Convoy_Hitch");
                Program.Check(host.Sent == 1 && host.SentTarget == one.shown && *(Sim.Entity*)(host.Bytes + hitch.At("body")) == car
                    && *(Sim.Entity*)(host.Bytes + hitch.At("axle") + axle.At("left")) == at, "a command's body and a struct's wheel are sent as their entities" + string.Join("\n", host.Said));
                fixed (byte* items = host.HeldItems)
                    Program.Check(*(Sim.Entity*)items == behind && *(Sim.Entity*)(items + 16) == default && *(Sim.Entity*)(items + 32) == at, "...and a list's each");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
                Marshal.FreeHGlobal((IntPtr)row);
            }
        }

        // ---- Run ----

        static void Running()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "views"));
            var views = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "views", "Weaver.Views.dll"));
            var lampType = views.GetType("Views.Lamp", true);
            var bellType = views.GetType("Views.Bell", true);
            var ownerType = views.GetType("Views.Owner", true);
            var clockType = views.GetType("Views.Clock", true);
            var hitType = views.GetType("Views.Hit", true);
            var seen = views.GetType("Views.Seen", true);
            object Seen(string name) => seen.GetField(name).GetValue(null);
            var register = views.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any);
            register.Invoke(null, null);
            register.Invoke(null, null); // A Play with the last one's statics kept says them again
            var viewings = Sim.IdentityWeave.Views.Where(v => v.Class == lampType).ToList();
            var hearings = Sim.IdentityWeave.Hearings.Where(h => h.Class == lampType).ToList();
            Program.Set(viewings.Select(v => v.Method), "Show Glow", "each [View] is said as the assembly loads, once however often it loads");
            Program.Set(hearings.Select(h => h.Method + ":" + h.Event.Name + (h.Verified ? ":verified" : "")),
                "ShowHit:Hit ShowConfirmed:Hit:verified Ping:Hit:verified OnSpawned:Spawned OnDestroyed:Destroyed OnShown:Shown:verified OnHidden:Hidden:verified",
                "...and each [On<T>, Local], with its event and whether it waits for the server");
            Program.Check(!Sim.IdentityWeave.Views.Any(v => v.Class == bellType), "...and nothing of a class with none");
            var gaugeType = views.GetType("Views.Gauge", true);
            var speed = Sim.IdentityWeave.Views.First(v => v.Class == gaugeType);
            var show = viewings.First(v => v.Method == "Show");
            var glow = viewings.First(v => v.Method == "Glow");
            var hit = hearings.First(h => h.Method == "ShowHit");
            var confirmed = hearings.First(h => h.Method == "ShowConfirmed");
            var ping = hearings.First(h => h.Method == "Ping");
            var onSpawned = hearings.First(h => h.Method == "OnSpawned");
            var onDestroyed = hearings.First(h => h.Method == "OnDestroyed");
            var onShown = hearings.First(h => h.Method == "OnShown");
            var onHidden = hearings.First(h => h.Method == "OnHidden");

            using var host = new Host();
            Sim.IdentityHost.Current = host;
            host.Generation++;
            var bytes = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                var lamp = (Sim.SimulatedIdentity)Activator.CreateInstance(lampType);
                var bell = (Sim.SimulatedIdentity)Activator.CreateInstance(bellType);
                var entity = new Sim.Entity(4, 4);
                lamp.shown = bell.shown = entity;
                lamp.beside = bell.beside = new[] { lamp, bell };
                lampType.GetField("brightness").SetValue(lamp, 7);

                show.Call(lamp);
                Program.Same((int)Seen("Shows"), 1, "a [View] is called for the object");
                Program.Same((int)Seen("Brightness"), 7, "...and reads its fields");

                glow.Call(lamp);
                Program.Same((int)Seen("Glows"), 0, "a [View] that takes a component isn't called for an entity without it");
                var owner = Activator.CreateInstance(ownerType);
                ownerType.GetField("seat").SetValue(owner, 3);
                host.Values[(entity, ownerType)] = owner;
                var clock = Activator.CreateInstance(clockType);
                clockType.GetField("ticks").SetValue(clock, 9);
                host.Singles[clockType] = clock;
                glow.Call(lamp);
                Program.Same((int)Seen("Glows"), 1, "...and is, for one with it");
                Program.Same((int)Seen("Seat"), 3, "...handed the entity's component as the frame has it");
                Program.Same((int)Seen("Ticks"), 9, "...the match's singleton");
                Program.Check(ReferenceEquals(Seen("Bell"), bell), "...the other class on its object");
                Program.Check(((Sim.Entity)Seen("Self")).Equals(entity), "...and the entity");
                bell.lost = true;
                glow.Call(lamp);
                Program.Same((int)Seen("Glows"), 1, "...and not called where the other class it takes is one the entity lost");
                bell.lost = false;
                host.Singles.Remove(clockType);
                glow.Call(lamp);
                Program.Same((int)Seen("Ticks"), 0, "...a singleton the game hasn't handed as zero");

                // The object's own body: none on it (the stand-in's GetComponent finds nothing), then one kept
                var gauge = (Sim.SimulatedIdentity)Activator.CreateInstance(gaugeType);
                gauge.shown = entity;
                speed.Call(gauge);
                Program.Same((int)Seen("Speeds"), 0, "a [View] handed the object's body isn't called where the object has none");
                var rb = new Sim.PurrRigidbody();
                gauge.owns = new UnityEngine.Component[] { rb };
                speed.Call(gauge);
                speed.Call(gauge);
                Program.Same((int)Seen("Speeds"), 2, "...and is, each frame, where it has one");
                Program.Check(ReferenceEquals(Seen("Body"), rb), "...handed the body kept on the object");

                // ...and a field that keeps the object's own wheel gives plain C# the same
                var treadType = views.GetType("Views.Tread", true);
                var tread = (Sim.SimulatedIdentity)Activator.CreateInstance(treadType);
                tread.shown = entity;
                var asked = treadType.GetProperty("Mine");
                Program.Check(asked.GetValue(tread) == null, "a field that keeps the object's own wheel is null where the object has none");
                var tire = new Sim.PurrWheelCollider();
                tread.owns = new UnityEngine.Component[] { tire };
                Program.Check(ReferenceEquals(asked.GetValue(tread), tire), "...and the wheel, where only the simulation's code gives the field its own");

                // A static [View], once for the frame, handed the match's singleton as the frame has it
                var boardType = views.GetType("Views.Board", true);
                var boards = Sim.IdentityWeave.StaticViews.Where(v => v.Class == boardType).ToList();
                Program.Set(boards.Select(v => v.Method), "Tally Lamps Seats Drifts Settles Bodies", "a static [View] is said as the assembly loads, once however often it loads");
                var bodies = boards.First(v => v.Method == "Bodies");
                Program.Check(bodies.Over == typeof(Sim.PurrRigidbody), "a body alone selects the rows for a static view");
                var bodyRows = new Listed();
                bodyRows.All.Add((null, entity));
                bodyRows.All.Add((null, new Sim.Entity(42, 42)));
                host.Shown[entity] = new[] { gauge };
                bodies.Each(bodyRows);
                host.Shown.Remove(entity);
                Program.Same((int)Seen("Speeds"), 3, "the static view skipped the row with no shown body");
                Program.Check(ReferenceEquals(Seen("Body"), rb), "the static view received the same body as the instance view");
                var tally = boards.First(v => v.Method == "Tally");
                clockType.GetField("ticks").SetValue(clock, 5);
                host.Singles[clockType] = clock;
                tally.Call();
                Program.Same((int)Seen("Boards"), 1, "...called with no object");
                Program.Same((int)Seen("BoardTicks"), 10, "...handed the singleton, `in` and by value");
                host.Singles.Remove(clockType);

                // A static [View] for each entity: over a class's objects, or a component's rows, with its filters
                var lamps = boards.First(v => v.Method == "Lamps");
                var seats = boards.First(v => v.Method == "Seats");
                Program.Check(lamps.Call == null && lamps.Each != null && lamps.Over == lampType, "a static [View] handed a class goes through its objects");
                Program.Check(seats.Call == null && seats.Each != null && seats.Over == ownerType, "...and one handed a component alone, through its rows");
                Program.Check(tally.Pass == 0 && lamps.Pass == 0 && string.Join(",", lamps.After) == "Views.Board.Tally" && seats.Pass == 1 && seats.After.Length == 0
                    && Sim.IdentityWeave.NativePasses == 1, "...each with its pass and the plain views it comes after, and the game's native passes");
                var litType = views.GetType("Views.Lit", true);
                var panelType = views.GetType("Views.Panel", true);
                host.Types.Add(new Laid("Views.Owner", "component", 4).With("seat", 0, 4, "int"));
                host.Types.Add(new Laid("Views.Lit", "component", 0));
                host.Components[ownerType] = "Views.Owner";
                host.Components[litType] = "Views.Lit";
                host.LocalPlayerPlace = 2;
                var listed = new Listed();
                Sim.SimulatedIdentity Placed(int at, int? seat, bool lit, uint owner)
                {
                    var one = (Sim.SimulatedIdentity)Activator.CreateInstance(lampType);
                    var beside = (Sim.SimulatedIdentity)Activator.CreateInstance(bellType);
                    var at_ = new Sim.Entity((ulong)at, 1);
                    one.shown = beside.shown = at_;
                    one.beside = beside.beside = new[] { one, beside };
                    host.Shown[at_] = one.beside;
                    var has = new HashSet<int>();
                    if (seat != null)
                    {
                        var held = Activator.CreateInstance(ownerType);
                        ownerType.GetField("seat").SetValue(held, seat.Value);
                        host.Values[(at_, ownerType)] = held;
                        has.Add(host.Index("Views.Owner"));
                    }
                    if (lit) has.Add(host.Index("Views.Lit"));
                    host.Entities[at_] = has;
                    host.EntityOwners[at_] = owner;
                    listed.All.Add((one, at_));
                    return one;
                }
                Placed(20, 13, false, 2);           // Called, and throws: the next goes on
                var mine = Placed(21, 3, false, 2); // Called
                Placed(22, 5, false, 1);            // Another machine's: [WithOwnership] leaves it
                Placed(23, 7, true, 2);             // Lit: [Without(typeof(Lit))] leaves it
                Placed(24, null, false, 2);         // No Owner: [With(typeof(Owner))] leaves it
                var panel = Activator.CreateInstance(panelType);
                panelType.GetField("lamps").SetValue(panel, 10);
                host.Singles[panelType] = panel;
                lamps.Each(listed);
                Program.Same((int)Seen("Lamps"), 2, "...called for each entity its filters keep, this machine's, and on past one that threw");
                Program.Same((int)Seen("Seat"), 3, "...handed the entity's component");
                Program.Check(((Sim.Entity)Seen("Self")).Equals(mine.shown), "...the entity");
                Program.Check(ReferenceEquals(Seen("Bell"), mine.beside[1]), "...the other class on its object");
                Program.Same((int)panelType.GetField("lamps").GetValue(host.Singles[panelType]), 12, "...and this machine's singleton it takes `ref`, written back");
                Program.Same(host.SetSingles, 1, "...once, after the entities");
                listed.At = 0;
                for (var i = 0; i < listed.All.Count; i++) listed.All[i] = (null, listed.All[i].Entity);
                seats.Each(listed);
                Program.Same((int)Seen("Seats"), 13 + 3 + 5 + 7, "...and one over a component's rows, for each with it");

                // [Verified]: the confirmed world's values beside the frame's. The confirmed world has 20 (seat 10) and
                // 21 (seat 1), and not 22 or 23, whose spawns aren't confirmed yet, nor 24
                var confirmedClock = Activator.CreateInstance(clockType);
                clockType.GetField("ticks").SetValue(confirmedClock, 4);
                host.ConfirmedSingles[clockType] = confirmedClock;
                void Confirm(int at, int seat)
                {
                    var held = Activator.CreateInstance(ownerType);
                    ownerType.GetField("seat").SetValue(held, seat);
                    var e = new Sim.Entity((ulong)at, 1);
                    host.Confirmed[(e, ownerType)] = held;
                    if (!host.ConfirmedRows.TryGetValue(host.Index("Views.Owner"), out var rows)) host.ConfirmedRows[host.Index("Views.Owner")] = rows = new List<Sim.Entity>();
                    rows.Add(e);
                }
                Confirm(20, 10);
                Confirm(21, 1);
                var drifts = boards.First(v => v.Method == "Drifts");
                Program.Check(drifts.Over == ownerType, "a static [View] with a [Verified] component beside a component goes through the frame's rows");
                listed.At = 0;
                drifts.Each(listed);
                Program.Same((int)Seen("Drift"), (13 - 10) + (3 - 1), "...called where the confirmed world has the entity, handed both values");
                Program.Same((int)Seen("DriftTicks"), 4, "...and the singleton as the server confirmed it");
                var settles = boards.First(v => v.Method == "Settles");
                Program.Check(settles.Over == ownerType, "...and one whose components are all [Verified] through the confirmed world's rows");
                settles.Entities.Begin();
                settles.Each(settles.Entities);
                Program.Same((int)Seen("Settled"), 10 + 1, "...each entity the confirmed world has, with its confirmed value");
                var scaleType = views.GetType("Views.Scale", true);
                var steady = Sim.IdentityWeave.Views.First(v => v.Class == scaleType);
                var scale = (Sim.SimulatedIdentity)Activator.CreateInstance(scaleType);
                scale.shown = new Sim.Entity(22, 1);
                steady.Call(scale);
                Program.Same((int)Seen("Steadies"), 0, "a class's [View] that takes a [Verified] component isn't called where the confirmed world hasn't it");
                scale.shown = new Sim.Entity(21, 1);
                steady.Call(scale);
                Program.Same((int)Seen("Steadies"), 1, "...and is where it has");
                Program.Check((int)Seen("SteadySeat") == 1 && (int)Seen("SteadyTicks") == 4, "...handed the confirmed component and singleton");
                host.ConfirmedSingles.Remove(clockType);

                host.Events[hitType] = (6, 4u);
                Program.Same(hit.Find(host, out var size), 6, "an [On, Local]'s event is found in the running game");
                Program.Same(size, 4u, "...with its bytes");
                *(int*)bytes = 12;
                hit.Read((IntPtr)bytes, 4);
                hit.Call(lamp);
                hit.Forget();
                Program.Same((int)Seen("Hits"), 1, "an [On, Local] is called for the object");
                Program.Same((int)Seen("Amount"), 12, "...handed what was heard");
                *(int*)bytes = 30;
                confirmed.Find(host, out _); // What reads its event, as the runtime takes it once a game
                ping.Find(host, out _);
                confirmed.Read((IntPtr)bytes, 4);
                confirmed.Call(lamp);
                confirmed.Forget();
                Program.Same((int)Seen("Confirmed"), 1, "...and one that takes it `in`");
                Program.Same((int)Seen("Amount"), 30, "...handed it too");
                ping.Read((IntPtr)bytes, 4);
                ping.Call(lamp);
                ping.Forget();
                Program.Same((int)Seen("Pings"), 1, "...and a zero-parameter [On<T>, Local, Verified] handler");

                host.Events[typeof(Sim.Events.Spawned)] = (10, 0u);
                host.Events[typeof(Sim.Events.Destroyed)] = (11, 0u);
                host.Events[typeof(Sim.Events.Shown)] = (12, 0u);
                host.Events[typeof(Sim.Events.Hidden)] = (13, 0u);
                Program.Same(onSpawned.Find(host, out var zeroSize), 10, "Events.Spawned is found in the running game");
                Program.Same(zeroSize, 0u, "...with zero bytes");
                foreach (var one in new[] { onDestroyed, onShown, onHidden }) one.Find(host, out _);
                onSpawned.Read((IntPtr)bytes, 0); onSpawned.Call(lamp); onSpawned.Forget();
                onDestroyed.Read((IntPtr)bytes, 0); onDestroyed.Call(lamp); onDestroyed.Forget();
                onShown.Read((IntPtr)bytes, 0); onShown.Call(lamp); onShown.Forget();
                onHidden.Read((IntPtr)bytes, 0); onHidden.Call(lamp); onHidden.Forget();
                Program.Same((int)Seen("Spawned"), 1, "[On<Events.Spawned>, Local] runs");
                Program.Same((int)Seen("Destroyed"), 1, "[On<Events.Destroyed>, Local] runs");
                Program.Same((int)Seen("Shown"), 1, "[On<Events.Shown>, Local, Verified] runs");
                Program.Same((int)Seen("Hidden"), 1, "[On<Events.Hidden>, Local] with [Verified] in parameter runs");

                host.Events.Clear();
                Program.Same(hit.Find(host, out _), -1, "an event the running game hasn't is found as none");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityHost.Current = null;
            }
            Program.Same(Sim.IdentityWeave.Single<Sim.Entity>(), default(Sim.Entity), "with no game, a singleton is zero");
        }

        // The entities a static [View] is handed, as the test lists them
        sealed class Listed : Sim.IdentityEntities
        {
            public readonly List<(Sim.SimulatedIdentity One, Sim.Entity Entity)> All = new List<(Sim.SimulatedIdentity, Sim.Entity)>();
            public int At;

            internal override void Begin() => At = 0;

            public override bool Next(out Sim.SimulatedIdentity one, out Sim.Entity entity)
            {
                if (At >= All.Count)
                {
                    one = null;
                    entity = default;
                    return false;
                }
                (one, entity) = All[At++];
                return true;
            }
        }
    }
}
