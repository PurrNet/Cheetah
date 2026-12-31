// What the post-processor wrote, read back from the woven assemblies: the attributes, each fill's stores, each
// command's new body, which calls were answered for the entity, which writes of [Local] fields are said, and what is
// said as the assembly loads.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;

namespace WeaverTests
{
    static class Written
    {
        // The fields Body's fill stores, by the C# fields' own names (a struct's by its own fields': Custom's a and b
        // are stored for `custom` and for `deep.inner`): what plain C# of the game's assembly reads of the match's,
        // and of this machine's what the simulation's own code writes
        const string ReadByPlainCode = "mass velocity spin hits awake team mood label owner big precise facing <Score>k__BackingField"
                                       + " history a b partner a b mood title at aim weights teams partners path seen note picked drawn"
                                       + " customs a a b b"; // A list of structs: each element's values, over what it had and into one added

        public static void Run(List<WeaveMessage> saidOfGame, List<WeaveMessage> saidOfOther, List<WeaveMessage> saidBare)
        {
            using var woven = new DefaultAssemblyResolver();
            woven.AddSearchDirectory(Path.Combine(Program.Here, "woven"));
            woven.AddSearchDirectory(Program.Here);
            using var game = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "woven", "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = woven });
            using var other = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "woven", "Weaver.Other.dll"), new ReaderParameters { AssemblyResolver = woven });
            using var bare = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "bare", "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = woven });
            using var bareOther = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "bare", "Weaver.Other.dll"), new ReaderParameters { AssemblyResolver = woven });
            using var gameBefore = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = woven });
            using var otherBefore = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Other.dll"), new ReaderParameters { AssemblyResolver = woven });

            Program.Part("what was said", () => Said(saidOfGame, saidOfOther, saidBare));
            Program.Part("the attributes", () => Stamps(game.MainModule, true));
            Program.Part("the attributes with no facts", () => Stamps(bare.MainModule, false));
            Program.Part("the fills", () => Fills(game.MainModule, true));
            Program.Part("the fills with no facts", () => Fills(bare.MainModule, false));
            Program.Part("the writes", () => Writes(game.MainModule, true));
            Program.Part("the writes with no facts", () => Writes(bare.MainModule, false));
            Program.Part("the commands", () => Commands(game.MainModule, true));
            Program.Part("the commands with no facts", () => Commands(bare.MainModule, false));
            Program.Part("the game's ScriptableObject assets", () => Rows(game.MainModule, true));
            Program.Part("the game's ScriptableObject assets with no facts", () => Rows(bare.MainModule, false));
            Program.Part("the match's players", () => Players(game.MainModule, true));
            Program.Part("the match's players with no facts", () => Players(bare.MainModule, false));
            Program.Part("the match's characters", () => Letters(game.MainModule, true));
            Program.Part("the match's characters with no facts", () => Letters(bare.MainModule, false));
            Program.Part("the questions", () => Asking(game.MainModule));
            Program.Part("the registration", () => Registration(game.MainModule, true));
            Program.Part("the registration with no facts", () => Registration(bare.MainModule, false));
            Program.Part("the other assembly", () => Other(other.MainModule, true));
            Program.Part("the other assembly with no facts", () => Other(bareOther.MainModule, false));
            // The woven code names nothing its assembly didn't reference (a reference to the editor's own core library
            // would not load in a player), but the module of Unity's that has the attribute for code run as an
            // assembly loads: the fixture's UnityEngine.CoreModule forwards it there, as Unity 7000's does, and a
            // reference names where a type is
            const string loading = "UnityEngine.ScriptingModule";
            Program.Set(game.MainModule.AssemblyReferences.Select(r => r.Name), string.Join(" ", gameBefore.MainModule.AssemblyReferences.Select(r => r.Name)) + " " + loading, "the game's references, woven");
            // ...and the API, which a script reading another assembly's classes named nothing of until now
            Program.Check(!otherBefore.MainModule.AssemblyReferences.Any(r => r.Name == IdentityWeaver.ApiAssembly), "the other assembly named nothing of the API as it was compiled");
            Program.Set(other.MainModule.AssemblyReferences.Select(r => r.Name), string.Join(" ", otherBefore.MainModule.AssemblyReferences.Select(r => r.Name)) + " " + IdentityWeaver.ApiAssembly + " " + loading, "the other assembly's references, woven");
        }

        // Woven with what purr's build says the rest of the game's code does (Program.Uses): `counted`, which Body's
        // own C# leaves to plain C#, is read by a `.purr` view, so plain C#'s writes of it are said and sent; `who`,
        // which a `.purr` view writes, is stored from the simulation's; `drawn` is as the lowering said it
        public static void Used()
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "used"));
            resolver.AddSearchDirectory(Program.Here);
            using var game = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "used", "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = resolver });
            using var other = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "used", "Weaver.Other.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var body = Class(game.MainModule, "Body");
            Program.Same(Bits(Method(body, "LateUpdate")), "2", "a [Local] field a .purr view reads is said where plain C# writes it");
            Program.Same(Bits(Method(body, "Aim")), "3 4 5 6 2", "...in each method that writes it");
            Program.Same(Bits(Method(body, "Update")), "0 1", "...and the fields the class's own code reads are said as they were");
            Program.Set(Loaded(Method(body, IdentityWeaver.PutName)), "seen who feeling note aimedAt a b glow counted", "it is among the fields sent, and one the simulation's code only writes is not");
            Program.Set(Stored(Method(body, IdentityWeaver.FillAnyName)), ReadByPlainCode + " unread aimedAt who", "a [Local] field a .purr view writes is stored from the simulation's value");
            Program.Same(Bits(Method(other.MainModule.GetType("Elsewhere", "Hud"), "Mark")), "0 2", "another assembly's write of the field is said too");
        }

        // What is woven is not woven again, and what has nothing of the package's is left alone
        public static void Again()
        {
            var said = new List<WeaveMessage>();
            Program.Check(!Program.Weave("Weaver.Game", IdentityFacts.Read(Program.Facts, "Weaver.Game"), null, said, "woven"), "a woven assembly is not woven again");
            Program.Check(!Program.Weave("Weaver.Other", null, null, said, "woven"), "nor one with no class of its own");
            Program.Check(!Program.Weave("UnityEngine.CoreModule", null, null, said), "an assembly with nothing of a simulated class in it is left as it is");
            Program.Check(!Program.Weave("PurrNet.Cheetah.Api", null, null, said), "...the API itself too");
            Program.Same(said.Count, 0, "nothing is said of what isn't woven" + Program.Told(said));

            // The lowering's count of what a command sends against the post-processor's own: an error, not a
            // command that writes its values where the game doesn't have them
            var json = File.ReadAllText(Path.Combine(Program.Facts, "Weaver.Game.identities.json"));
            var moved = json.Replace("\"method\": \"Fire\", \"payload\": [3]", "\"method\": \"Fire\", \"payload\": [3, 1]");
            Program.Check(moved != json, "the test's own edit of the facts");
            Program.Weave("Weaver.Game", IdentityFacts.Parse(moved), null, said);
            var errors = said.Where(m => m.Error).ToList();
            Program.Same(errors.Count, 1, "a command the two read otherwise is an error" + Program.Told(said));
            if (errors.Count == 1)
            {
                Program.Check(errors[0].Text.Contains("Launcher.Fire") && errors[0].Text.Contains("2 values") && errors[0].Text.Contains("1 in the compiled class (Vector3 toward)"), "...that says which and how: " + errors[0].Text);
                Program.Check(errors[0].Text.Contains("pass that value as an Entity, a number or an enum instead"), "...and what the developer can do: " + errors[0].Text);
                Program.Same(errors[0].Code, "PCS0606", "...with its code");
                Program.Check(errors[0].File != null && errors[0].File.EndsWith("Launcher.cs", StringComparison.Ordinal) && errors[0].Line >= 21 && errors[0].Line <= 24, $"...at the method: {errors[0].File}({errors[0].Line})");
            }
        }

        // A class's shown lines are written twice by one compile: the lowering's record, which the game is built
        // from, and the generated part, which Unity runs. A build in which the two disagree is refused, with what
        // disagrees and what to do, at the method the line is in.
        public static void Halves()
        {
            var json = File.ReadAllText(Path.Combine(Program.Facts, "Weaver.Game.identities.json"));
            void Refused(string what, string says, string old = null, string with = null, Action<ModuleDefinition> change = null, bool placed = true)
            {
                var edited = old == null ? json : json.Replace(old, with);
                Program.Check(old == null || edited != json, $"the test's own edit of the facts, for {what}");
                var said = new List<WeaveMessage>();
                Program.WeaveChanged(IdentityFacts.Parse(edited), said, change);
                var errors = said.Where(m => m.Error).ToList();
                Program.Same(errors.Count, 1, $"{what} is one error" + Program.Told(said));
                if (errors.Count != 1) return;
                var text = errors[0].Text;
                Program.Same(errors[0].Code, "PCS0609", $"{what}: its code");
                Program.Check(text.Contains(says), $"{what}: says `{says}`: {text}");
                Program.Check(text.Contains("Reimport a script of Weaver.Game") && text.Contains("Library/Purr/csharp/Weaver.Game.identities.json"), $"{what}: says what to do, and which file the record is: {text}");
                if (placed) Program.Check(errors[0].File != null && errors[0].File.EndsWith("Shown.cs", StringComparison.Ordinal) && errors[0].Line >= 27 && errors[0].Line <= 33, $"{what}: said at the method the line is in: {errors[0].File}({errors[0].Line})");
            }

            // As compiled and as recorded: nothing is said of the two classes
            var agreed = new List<WeaveMessage>();
            Program.WeaveChanged(IdentityFacts.Parse(json), agreed, null);
            Program.Check(!agreed.Any(m => m.Error), "a build whose two halves agree is no error" + Program.Told(agreed));

            // The record is another compile's
            Refused("a line the game sends under another number", "the game sends line 77, but the compiled `Purr__Once0` plays line 1928826991", "\"id\": 1928826991", "\"id\": 77");
            Refused("a line the game hands another number of values", "the game sends 2 values, but the compiled `Purr__Once0` takes 1",
                "\"values\": [{ \"name\": \"raised.by\", \"type\": \"int\" }], \"reads\": [] },", "\"values\": [{ \"name\": \"raised.by\", \"type\": \"int\" }, { \"name\": \"level\", \"type\": \"int\" }], \"reads\": [] },");
            Refused("a line the compiled class has no method for", "the compiled class has no `Purr__Once4` to run it", "\"id\": 1928826991, \"plays\": \"Purr__Once0\"", "\"id\": 1928826991, \"plays\": \"Purr__Once4\"");
            Refused("a kept line the compiled class has no method for", "the line kept true at line 32 of `OnRaised`: the compiled class has no `Purr__Kept3` to run it", "\"plays\": \"Purr__Kept0\"", "\"plays\": \"Purr__Kept3\"");
            Refused("a kept line that follows a field the class keeps no copy of", "the compiled class keeps no copy of `ceiling`", "\"follows\": [\"level\"]", "\"follows\": [\"level\", \"ceiling\"]");
            Refused("a class compiled with a View or a raise the record has none of", "the compiled class has `Purr__Kept0`, which isn't in the file",
                "        { \"timing\": \"kept\", \"method\": \"OnRaised\", \"line\": 32, \"lines\": 1, \"plays\": \"Purr__Kept0\", \"follows\": [\"level\"] }", "        { \"timing\": \"once\", \"method\": \"OnRaised\", \"line\": 30, \"lines\": 1, \"event\": \"PurrShown_Weaver_Game_int\", \"id\": 1928826991, \"plays\": \"Purr__Once0\", \"values\": [{ \"name\": \"raised.by\", \"type\": \"int\" }], \"reads\": [] }", placed: false);

            // The class is another compile's: the generator didn't run, or wrote for other scripts
            TypeDefinition Lamp(ModuleDefinition module) => module.GetType("Fixture.Lamp");
            Refused("a class compiled with no part at all", "the compiled class has no `Purr__Once0` to run it", change: module =>
            {
                var lamp = Lamp(module);
                foreach (var method in lamp.Methods.Where(m => m.Name.StartsWith("Purr__", StringComparison.Ordinal) || m.HasOverrides).ToList()) lamp.Methods.Remove(method);
                foreach (var field in lamp.Fields.Where(f => f.Name.StartsWith("Purr__", StringComparison.Ordinal)).ToList()) lamp.Fields.Remove(field);
                lamp.Interfaces.Clear();
            });
            Refused("a class compiled with no number for its line", "the compiled class has no number for `Purr__Once0`", change: module => Lamp(module).Fields.Remove(Lamp(module).Fields.First(f => f.Name == "Purr__Line0")));
            Refused("a class compiled with another number for its line", "the compiled `Purr__Once0` plays line 5", change: module => Lamp(module).Fields.First(f => f.Name == "Purr__Line0").Constant = 5);
            Refused("a class that is no IShownOnce", "the compiled class isn't an IShownOnce",
                change: module => Lamp(module).Interfaces.Remove(Lamp(module).Interfaces.First(i => i.InterfaceType.Name == "IShownOnce")));
            Refused("a class that is no IShownKept", "the compiled class isn't an IShownKept",
                change: module => Lamp(module).Interfaces.Remove(Lamp(module).Interfaces.First(i => i.InterfaceType.Name == "IShownKept")));
            Refused("a kept line whose method takes values", "the compiled `Purr__Kept0` takes values",
                change: module => Lamp(module).Methods.First(m => m.Name == "Purr__Kept0").Parameters.Add(new ParameterDefinition(module.TypeSystem.Int32)));
        }

        static void Said(List<WeaveMessage> ofGame, List<WeaveMessage> ofOther, List<WeaveMessage> bare)
        {
            Program.Same(ofGame.Count(m => m.Error), 0, "no error of the game" + Program.Told(ofGame));
            // Each says its code, the post-processor's PCS0600 to PCS0699, which Unity prints as the C# compiler's own
            // (`Body.cs(122,13): warning PCS0601: ...`): a tool that scans for diagnostics by their code finds them
            var all = ofGame.Concat(ofOther).Concat(bare).ToList();
            Program.Check(all.All(m => m.Code != null && m.Code.Length == 7 && m.Code.StartsWith("PCS06", StringComparison.Ordinal) && m.Code != IdentityWeaver.Codes.Failed), "every message has a code of the post-processor's" + Program.Told(all));
            string CodeOf(List<WeaveMessage> of, string about) => of.FirstOrDefault(m => m.Text.Contains(about))?.Code;
            Program.Same(CodeOf(ofGame, "Body.names is read"), "PCS0601", "a field plain C# isn't shown, read");
            Program.Same(CodeOf(ofOther, "Body.names is read"), "PCS0601", "...in another assembly too");
            Program.Same(CodeOf(ofGame, "Body.picked is set"), "PCS0603", "a [Local] field a write can't pass");
            Program.Same(CodeOf(ofGame, "Body.drawn is set"), "PCS0604", "a [Local] field the simulation only writes");
            Program.Same(CodeOf(ofGame, "Launcher.QueueUnsupported takes"), "PCS0605", "a command's value a call can't pass");
            Program.Same(CodeOf(ofGame, "needs `Fixture.Elsewhere.Gone`"), "PCS0608", "a needed class no referenced assembly has");
            Program.Same(CodeOf(bare, "compiled without"), "PCS0607", "no facts");
            Program.Same(ofGame.Count, 7, "what is said of the game" + Program.Told(ofGame));
            // A field plain C# reads and isn't shown: said once, where it is read, with what it is
            Place(ofGame, "Body.names is read", "Action values", "Body.cs", 122, 122);
            // A list of structs of the game's own is shown (collections.md): nothing is said of it
            Program.Check(!ofGame.Any(m => m.Text.Contains("Body.customs")) && !bare.Any(m => m.Text.Contains("Body.customs")), "a list of the game's own structs is not said" + Program.Told(ofGame));
            // ...a struct one of whose fields isn't shown is not shown at all
            Place(ofGame, "Body.odd is read", "Action values", "Body.cs", 122, 122);
            // ...and text the code reads as a tag, which the match keeps as which tag it holds: the object's own value
            Place(ofGame, "Body.aims is read", "text of tag fields", "Body.cs", 122, 122);
            // A helper reached only from a simulated coroutine's or async method's steps is the simulation's
            Program.Check(!ofGame.Any(m => m.Text.Contains("Body.cells")) && !bare.Any(m => m.Text.Contains("Body.cells")), "what helpers of a simulated coroutine and async method read is not said" + Program.Told(ofGame));
            // A list, a struct of the game's own and a reference to another entity are shown: nothing is said of them
            Program.Check(!ofGame.Any(m => m.Text.Contains("Body.history") || m.Text.Contains("Body.custom ") || m.Text.Contains("Body.partner") || m.Text.Contains("Body.deep")), "what plain C# is shown is not said" + Program.Told(ofGame));
            // An AnimationCurve is the Inspector's keys, which the match never changes: plain C#'s object of them is the
            // match's, and nothing is said of it, with the facts or without
            Program.Check(!ofGame.Any(m => m.Text.Contains("Tower.ramp")) && !bare.Any(m => m.Text.Contains("Tower.ramp")), "a curve plain C# reads is not said" + Program.Told(ofGame));
            // A [Local] field the simulation's code reads, written in plain C# with a value a write can't pass
            Place(ofGame, "Body.picked is set", "lists can't be passed yet", "Body.cs", 140, 140);
            // A [Local] field the simulation's code only writes, written in plain C# twice: lost, said once, at the first
            Place(ofGame, "Body.drawn is set", "view code overwrites it", "Body.cs", 143, 143);
            // A value a call can't pass: said at the command
            Place(ofGame, "Launcher.QueueUnsupported takes `orders`", "can't pass", "Launcher.cs", 43, 46);
            // A needed class no referenced assembly has: said, and no attribute written for it
            Program.Check(ofGame.Any(m => m.Text.Contains("Launcher needs `Fixture.Elsewhere.Gone`")), "a needed class that isn't there is said" + Program.Told(ofGame));
            // ...and in another assembly, said there too, from the others' facts
            Program.Same(ofOther.Count, 2, "what is said of the other assembly" + Program.Told(ofOther));
            // ...and what it reads that plain C# isn't shown, said where it reads it (the trial's tower defense read a
            // list from its Tests assembly with nothing said)
            Place(ofOther, "Body.names is read", "Action values", "Hud.cs", 38, 38);
            Program.Check(bare.Any(m => m.Text.Contains("Body.names is read") && m.File != null && m.File.EndsWith("Hud.cs", StringComparison.Ordinal)), "...with no facts too" + Program.Told(bare));
            Place(ofOther, "Body.drawn is set", "call a [Command]", "Hud.cs", 34, 34);
            // ...and nothing of what is no value of the match's: Unity's object the Inspector set, and a curve's keys (the
            // Identities project's editor scripts and recorder read their Images, Animators and curves, each said)
            Program.Check(!ofOther.Concat(bare).Any(m => m.Text.Contains("Body.sparks") || m.Text.Contains("Tower.ramp")), "what another assembly reads that is plain C#'s own is not said" + Program.Told(ofOther));
            // With no facts the same, but for what the facts alone say, and that there were none
            Program.Same(bare.Count, 6, "what is said with no facts" + Program.Told(bare));
            Program.Check(bare.Any(m => !m.Error && m.Text.Contains("Weaver.Game compiled without") && m.Text.Contains("Library/Purr/csharp/Weaver.Game.identities.json")), "weaving with no facts is said" + Program.Told(bare));
            Program.Check(!bare.Any(m => m.Text.Contains("Gone")), "...and nothing of what only the facts say");
        }

        static void Place(List<WeaveMessage> said, string about, string also, string file, int from, int to)
        {
            var found = said.Where(m => m.Text.Contains(about)).ToList();
            Program.Same(found.Count, 1, $"`{about}` is said once" + Program.Told(said));
            if (found.Count != 1) return;
            Program.Check(found[0].Text.Contains(also), $"`{about}` says `{also}`: {found[0].Text}");
            Program.Check(found[0].File != null && found[0].File.EndsWith(file, StringComparison.Ordinal) && found[0].Line >= from && found[0].Line <= to && found[0].Column > 0,
                $"`{about}` is said at {file}({from}): it was at {found[0].File}({found[0].Line},{found[0].Column})");
        }

        static TypeDefinition Class(ModuleDefinition module, string name)
        {
            var found = module.GetType("Fixture", name);
            if (found == null) throw new InvalidOperationException($"the woven assembly has no Fixture.{name}");
            return found;
        }

        // By the name its source has: a method the simulation runs is left no name Unity sends a message to (Hidden.cs)
        static MethodDefinition Method(TypeDefinition type, string name) => type.Methods.FirstOrDefault(m => m.Name == name || m.Name == IdentityMessages.Prefix + name);

        static List<CustomAttribute> Marks(ICustomAttributeProvider on, string attribute) => on.CustomAttributes.Where(a => a.AttributeType.FullName == "UnityEngine." + attribute).ToList();

        static IEnumerable<string> Required(TypeDefinition type) => Marks(type, "RequireComponent").Select(a => ((TypeReference)a.ConstructorArguments[0].Value).FullName);

        static IEnumerable<string> Stored(MethodDefinition method) =>
            method.Body.Instructions.Where(i => i.OpCode.Code == Code.Stfld).Select(i => ((FieldReference)i.Operand).Name);

        static IEnumerable<string> Texts(MethodDefinition method) =>
            method.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldstr).Select(i => (string)i.Operand);

        static IEnumerable<string> Loaded(MethodDefinition method) =>
            method.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldfld).Select(i => ((FieldReference)i.Operand).Name);

        // How many of a fill's stores are made only where the running game has the value (`if (place >= 0)`)
        static int Guards(MethodDefinition method) =>
            method.Body.Instructions.Count(i => (i.OpCode.Code == Code.Ble || i.OpCode.Code == Code.Beq) && i.Previous != null && i.Previous.OpCode.Code == Code.Ldc_I4_M1);

        // The [Local] fields a method says it wrote, by their numbers: what each IdentityWeave.Wrote is handed
        static string Bits(MethodDefinition method) =>
            string.Join(" ", method.Body.Instructions.Where(i => i.OpCode.Code == Code.Call && ((MethodReference)i.Operand).Name == "Wrote" && ((MethodReference)i.Operand).DeclaringType.Name == "IdentityWeave")
                .Select(i => i.Previous.OpCode.Code == Code.Ldc_I4 ? ((int)i.Previous.Operand).ToString() : "?"));

        // Each call of a method: Type.Method<Arguments>(its first parameter's type)
        static List<string> Called(MethodDefinition method)
        {
            var calls = new List<string>();
            foreach (var instruction in method.Body.Instructions)
            {
                if (instruction.OpCode.Code != Code.Call && instruction.OpCode.Code != Code.Callvirt && instruction.OpCode.Code != Code.Newobj) continue;
                var called = (MethodReference)instruction.Operand;
                var generic = called is GenericInstanceMethod made ? "<" + string.Join(",", made.GenericArguments.Select(a => a.Name)) + ">" : "";
                var first = called.Parameters.Count > 0 ? called.Parameters[0].ParameterType.Name : "";
                calls.Add($"{called.DeclaringType.Name}.{called.Name}{generic}({first})");
            }
            return calls;
        }

        // [DisallowMultipleComponent] on each simulated class, once, and [RequireComponent] for each class the facts
        // say it needs, and the package's PurrRigidbody for the Box3D.Body its code reads of one (PurrRigidbody2D for
        // Box2D's, which Tag's facts say), never Unity's own Rigidbody: a struct's component, Transform and a class that
        // isn't there are none of Unity's to require
        static void Stamps(ModuleDefinition game, bool facts)
        {
            foreach (var name in new[] { "Body", "Launcher", "Tag", "Quiet", "Sourced", "Lamp", "Bell", "Tower", "Seat", "Sign", "Kit" })
                Program.Same(Marks(Class(game, name), "DisallowMultipleComponent").Count, 1, $"[DisallowMultipleComponent] on {name}");
            foreach (var name in new[] { "Watcher", "Rules", "Board" })
            {
                Program.Same(Marks(Class(game, name), "DisallowMultipleComponent").Count, 0, $"no [DisallowMultipleComponent] on {name}, which is no simulated class");
                Program.Set(Required(Class(game, name)), "", $"no [RequireComponent] on {name}");
            }
            Program.Set(Required(Class(game, "Body")), "", "Body needs nothing");
            Program.Set(Required(Class(game, "Quiet")), "", "Quiet needs nothing");
            Program.Set(Required(Class(game, "Launcher")), facts ? "Fixture.Body PurrNet.Cheetah.PurrRigidbody" : "", "Launcher's [RequireComponent]");
            Program.Set(Required(Class(game, "Tag")), facts ? "Fixture.Body PurrNet.Cheetah.PurrRigidbody2D" : "", "Tag's [RequireComponent]");
            // ...both, where a class's code reaches both
            Program.Set(Required(Class(game, "Puck")), facts ? "PurrNet.Cheetah.PurrRigidbody PurrNet.Cheetah.PurrRigidbody2D" : "", "Puck's [RequireComponent]");
            // In the source already: kept, and not written again
            Program.Set(Required(Class(game, "Sourced")), "Fixture.Body", "Sourced's [RequireComponent], which its source has");
        }

        // A class's fill stores the fields plain C# reads and no other; the fill for what other assemblies read
        // stores every field plain C# can be shown; a class nothing reads has no fill of the first kind
        static void Fills(ModuleDefinition game, bool facts)
        {
            var body = Class(game, "Body");
            var fill = Method(body, IdentityWeaver.FillName);
            var any = Method(body, IdentityWeaver.FillAnyName);
            Program.Check(fill != null && any != null, "Body has its fills");
            // With no facts, nothing says what the simulation's own code does with a [Local] field: each one plain
            // code reads is stored (`tuned`'s two, and `glow` behind its property), and each could be
            var unsaid = facts ? "" : " a b glow";
            // ...nor that `aims` is read as a tag, which the match keeps as a number: with facts it is the object's own
            // value to plain C#, and is not stored; with none it is text like any other
            if (!facts) unsaid += " aims";
            if (fill != null)
            {
                // Not `unread` (only the simulation's code and OnValidate read it), not what plain C# isn't shown
                // (names, odd), not what is Unity's, and of what is this machine's not what the simulation's
                // code never writes (who, counted, feeling, tuned, glow) nor what no plain code reads (aimedAt)
                Program.Set(Stored(fill), ReadByPlainCode + unsaid, "what Body's fill stores");
                Program.Check(fill.IsStatic && fill.IsAssembly, "a fill is static, and the assembly's own");
                Program.Same(string.Join(" ", fill.Parameters.Select(p => p.ParameterType.Name)), "Body[] IntPtr[] IntPtr[] Int32 Int32[]", "a fill's parameters");
                Program.Same(Guards(fill), 0, "the fill of what is read stores each value without asking whether the game has it");
                // A list is filled where it is: made once where the object had none, and never again
                Program.Same(fill.Body.Instructions.Count(i => i.OpCode.Code == Code.Newobj), 7, "a fill makes a list where the object has none, and nothing else");
                Program.Check(!fill.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newarr), "...and boxes nothing");
                var calls = Called(fill);
                Program.Check(calls.Contains("IdentityWeave.Refer<Launcher>(IntPtr)") && calls.Contains("IdentityWeave.Elements(IntPtr)") && calls.Contains("List`1.RemoveRange(Int32)"), "a fill finds references and lists through the runtime: " + string.Join(" ", calls.Distinct()));
                Program.Check(calls.All(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal) || c.StartsWith("List`1.", StringComparison.Ordinal)), "...and calls nothing else: " + string.Join(" ", calls.Distinct()));
                // A list of plain values is offered to the runtime whole first, with its element's size in C#, and
                // its elements are stored one by one only where that says no: history, deep.weights, teams, path
                // and picked, and not partners, a list of references
                var offers = fill.Body.Instructions.Where(i => i.OpCode.Code == Code.Call && ((MethodReference)i.Operand).Name == "Stored").ToList();
                Program.Same(offers.Count, 5, "the lists a fill offers whole");
                Program.Same(string.Join(" ", offers.Select(i => i.Previous.OpCode.Code == Code.Sizeof ? ((TypeReference)i.Previous.Operand).Name : "?")), "Int32 Single Team Vector3 Int32", "...each with its element's size");
                Program.Check(offers.All(i => i.Next.OpCode.Code == Code.Brtrue && ((Instruction)i.Next.Operand).Offset > i.Offset), "...and past its own loop where the runtime took it");
            }
            if (any != null)
            {
                Program.Set(Stored(any), ReadByPlainCode + unsaid + " unread aimedAt" + (facts ? "" : " who counted feeling cells"), "what Body's fill for other assemblies' reading stores");
                Program.Check(Guards(any) > 30, "...each only where the running game has it");
            }

            var quiet = Class(game, "Quiet");
            Program.Check(Method(quiet, IdentityWeaver.FillName) == null, "a class whose fields no plain code of its assembly reads has no fill for them");
            Program.Set(Stored(Method(quiet, IdentityWeaver.FillAnyName)), "value rate dice vertices indices areas costs built", "...and one for what another assembly may read");
            var tag = Class(game, "Tag");
            Program.Check(Method(tag, IdentityWeaver.FillName) == null && Method(tag, IdentityWeaver.FillAnyName) == null, "a class with no field has no fill");
            var launcher = Class(game, "Launcher");
            // `fired` is read by the commands' code alone, which is the simulation's, and `found` and `body` are
            // this machine's with no code of the simulation's that writes them: plain C#'s own (with no facts to say
            // so, they are stored). `shotPrefab` is a prefab the simulation makes entities from (its facts' kind
            // "prefab"), which plain C# reads as Unity's own field, the prefab the Inspector set: nothing stores it.
            // With no facts nothing says it is a prefab, and a field of a simulated class's type is a reference
            if (facts) Program.Check(Method(launcher, IdentityWeaver.FillName) == null, "a field only a command's code reads is not stored, nor a [Local] one only plain C# writes, nor a prefab plain C# reads");
            else Program.Set(Stored(Method(launcher, IdentityWeaver.FillName)), "found body shotPrefab", "with no facts, a [Local] field plain code reads is stored");
            if (facts) Program.Check(Method(launcher, IdentityWeaver.FillAnyName) == null || !Stored(Method(launcher, IdentityWeaver.FillAnyName)).Contains("shotPrefab"), "...and no fill for another assembly's reading stores a prefab");
            // Read by a script that is no simulated class
            Program.Set(Stored(Method(Class(game, "Sourced"), IdentityWeaver.FillName)), "kept", "a field a plain script reads is stored");
            // A class's shown lines are plain code in its generated part: what a line kept true reads is stored, as
            // for any plain code, and a copy the part keeps of a field (Purr__kept_level) is no field of the game's,
            // with facts or with none
            Program.Set(Stored(Method(Class(game, "Lamp"), IdentityWeaver.FillName)), "level", "the field a line kept true follows is stored");
            Program.Set(Stored(Method(Class(game, "Lamp"), IdentityWeaver.FillAnyName)), "level ceiling", "...and the part's own copy of it is none of the class's fields");
            // Lines shown once that are handed what they read: nothing of the class is stored
            Program.Check(Method(Class(game, "Bell"), IdentityWeaver.FillName) == null, "a class whose lines are handed their values has no fill");
        }

        // A write of a [Local] field in plain C# is followed by a call that says which, where the simulation's own
        // code reads the field; the class has a method that writes those fields into the simulation's local fields;
        // and nothing is written into code that writes a field the simulation never reads
        static void Writes(ModuleDefinition game, bool facts)
        {
            var body = Class(game, "Body");
            // seen and who (0 and 1): the simulation's code reads both
            Program.Same(Bits(Method(body, "Update")), "0 1", "the [Local] fields Body.Update says it wrote");
            // counted (2) is plain C#'s own, which the facts say: with none, nothing says so
            Program.Same(Bits(Method(body, "LateUpdate")), facts ? "" : "2", "a [Local] field the simulation's code never reads is written as it was");
            // feeling, note, aimedAt, then a field of the struct `tuned` holds (its address taken to write); the
            // property is written by its setter, looking at the struct writes nothing
            Program.Same(Bits(Method(body, "Aim")), facts ? "3 4 5 6" : "3 4 5 6 2", "the [Local] fields Body.Aim says it wrote");
            Program.Same(Bits(Method(body, "set_Glow")), "8", "a property's setter says the field it writes");
            Program.Same(Bits(Method(body, "get_Glow")), "", "...and its getter nothing");
            Program.Same(Bits(Method(body, "Tune")), "6", "a struct written whole");
            var settle = body.NestedTypes.Single(t => t.Name.StartsWith("<Settle>", StringComparison.Ordinal));
            Program.Same(Bits(Method(settle, "MoveNext")), "4", "a [Local] field an async method writes after its await");
            // A list can't be passed: not said (and warned of, above)
            Program.Same(Bits(Method(body, "Pick")), "", "a [Local] list written is not said");
            Program.Same(Bits(Method(body, "Step")) + Bits(Method(body, "OnValidate")) + Bits(Method(body, ".ctor")), "", "the simulation's code, the editor's and a constructor say nothing");
            // What was written is still written: each field stored once more than it is said
            var aim = Method(body, "Aim");
            Program.Set(Stored(aim), "feeling note aimedAt a counted", "what Body.Aim stores, woven");
            Program.Check(!aim.Body.Instructions.Any(i => i.OpCode.Code == Code.Box), "...boxing nothing");

            var put = Method(body, IdentityWeaver.PutName);
            Program.Check(put != null && put.IsStatic && put.IsAssembly, "Body has the method that writes its [Local] fields into the simulation's");
            if (put != null)
            {
                Program.Same(string.Join(" ", put.Parameters.Select(p => p.ParameterType.Name)), "Body IntPtr Int32[] UInt64", "its parameters");
                // Those the simulation's code reads and a write can pass: not counted (unread), not picked (a list),
                // not drawn (only written by the simulation's code)
                Program.Set(Loaded(put), "seen who feeling note aimedAt a b glow" + (facts ? "" : " counted drawn"), "the fields it writes");
                Program.Check(!put.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newobj || i.OpCode.Code == Code.Newarr), "...making nothing");
            }
            var launcher = Class(game, "Launcher");
            Program.Check((Method(launcher, IdentityWeaver.PutName) == null) == facts, "a class whose [Local] fields the simulation's code never reads has no such method");
            Program.Same(Bits(Method(launcher, "Update")), facts ? "" : "0 1 0 0", "...and its writes of them are as written");
            foreach (var name in new[] { "Tag", "Quiet", "Sourced" }) Program.Check(Method(Class(game, name), IdentityWeaver.PutName) == null, $"{name}, with no [Local] field, has none");
        }

        // A [Command] method's body is the sending of it: the command by the name the facts give (or the lowering's
        // rule), each value a call passes by its parameter's name, and none of the method's own code
        static void Commands(ModuleDefinition game, bool facts)
        {
            var launcher = Class(game, "Launcher");
            Sends(launcher, "Fire", "Fixture.Launcher_Fire", "toward", true);
            // Only the sender is the match's to say. Both Entity arguments are sent.
            Sends(launcher, "Paint", facts ? "Fixture.Shots.Paint" : "Fixture.Launcher_Paint", "self team mood name loud other amount", true);
            // The World, a component and a singleton are handed to the method's code by the match
            Sends(launcher, "Push", "Fixture.Launcher_Push", "force", true);
            Sends(launcher, "Queue", "Fixture.Launcher_Queue", "orders", true);
            Sends(launcher, "OrderBatch", "Fixture.Launcher_OrderBatch", "first.team first.quantity more more[].team more[].quantity quote.prices quote.note", true);
            // Another entity's simulated class is a value the call sends (scenes.md's Hand.Take(Crate)), not one the
            // match hands the method
            Sends(launcher, "Take", "Fixture.Launcher_Take", "crate count", true);
            var rules = Class(game, "Rules");
            Sends(rules, "Restart", "Fixture.Rules_Restart", "round", false);
            // A static command's first Entity is who it is sent to
            Sends(rules, "Kick", "Fixture.Rules_Kick", "force by", false);
            // ...in a class in another, which may have one of the same name
            Sends(rules.NestedTypes.Single(t => t.Name == "Duels"), "Restart", "Fixture.Rules_Duels_Restart", "round", false);
            // A method the simulation runs that is no command keeps its code
            Program.Check(Stored(Method(Class(game, "Body"), IdentityMessages.Prefix + "Step")).Any(), "a [Simulate] method's code is left as written, under the name the post-processor leaves it (Hidden.cs)");
        }

        static void Sends(TypeDefinition type, string name, string purr, string values, bool identity)
        {
            var method = Method(type, name);
            var texts = Texts(method).ToList();
            Program.Same(texts.Count > 0 ? texts[0] : null, purr, $"{type.Name}.{name}'s command");
            Program.Same(texts.Count > 1 ? texts[1] : null, type.Name + "." + name, $"{type.Name}.{name}'s name in what is said of it");
            Program.Set(texts.Skip(2), values, $"what a call of {type.Name}.{name} sends");
            Program.Check(!Stored(method).Any(), $"{type.Name}.{name}'s own code is gone");
            var calls = Called(method);
            Program.Check(calls.Contains("IdentityCommand..ctor(String)") && calls.Contains("IdentityWeave.Begin(IdentityCommand)")
                          && calls.Contains("IdentityWeave.Send(IdentityCommand)"), $"{type.Name}.{name} begins and sends: {string.Join(" ", calls)}");
            Program.Check(calls.All(c => c.StartsWith("IdentityCommand.", StringComparison.Ordinal) || c.StartsWith("IdentityWeave.", StringComparison.Ordinal)
                || c == "List`1.get_Count()" || c == "List`1.get_Item(Int32)"), $"{type.Name}.{name} calls nothing else: {string.Join(" ", calls)}");
            // Nothing is boxed, and nothing made but the command itself, once (and its arrays with it)
            Program.Check(!method.Body.Instructions.Any(i => i.OpCode.Code == Code.Box), $"{type.Name}.{name} boxes nothing");
            Program.Same(method.Body.Instructions.Count(i => i.OpCode.Code == Code.Newobj), 1, $"{type.Name}.{name} makes its command and nothing else");
            var kept = type.Fields.FirstOrDefault(f => f.Name == IdentityWeaver.CommandPrefix + name);
            Program.Check(kept != null && kept.IsStatic && kept.IsPrivate && kept.FieldType.Name == "IdentityCommand", $"{type.Name}.{name}'s command is kept in a static field of the class");
            var send = (MethodReference)method.Body.Instructions.Last(i => i.OpCode.Code == Code.Call).Operand;
            Program.Same(send.Parameters[1].ParameterType.Name, identity ? "SimulatedIdentity" : "Entity", $"who {type.Name}.{name} is sent to");
        }

        // A field typed by a ScriptableObject class of the game's is a row of its data type: a fill hands plain C# the
        // asset the build baked the row from (a field, a list's element, a struct's field), and a write of a [Local]
        // one and a command's value send the asset's row, in the game's width. With no facts the same, by the
        // lowering's rule (a class of the game's own deriving from ScriptableObject).
        static void Players(ModuleDefinition game, bool facts)
        {
            var seat = Class(game, "Seat");
            var fill = Method(seat, IdentityWeaver.FillName);
            Program.Check(fill != null, "Seat has its fill");
            if (fill != null)
            {
                // player, the list waiting, the struct's player and round; of this machine's, not watched, which no
                // plain code reads, nor seen, plain C#'s own (with no facts to say so, seen is stored)
                Program.Set(Stored(fill), "player waiting player round" + (facts ? "" : " seen"), "what Seat's fill stores");
                var calls = Called(fill);
                // A list's element is read where the list had one there and where it is added
                Program.Same(calls.Count(c => c == "IdentityWeave.Player(IntPtr)"), 4, "a field, a list's element and a struct's field are each PurrNet's player of its place: " + string.Join(" ", calls.Distinct()));
                Program.Check(!calls.Contains("IdentityWeave.Stored(Object)"), "...and a list of players is not offered to the runtime whole: " + string.Join(" ", calls.Distinct()));
                Program.Check(calls.All(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal) || c.StartsWith("List`1.", StringComparison.Ordinal)), "...and nothing else is called: " + string.Join(" ", calls.Distinct()));
                Program.Check(!fill.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newarr), "...nor boxed");
            }
            var put = Method(seat, IdentityWeaver.PutName);
            Program.Check(put != null, "Seat has the method that writes its [Local] fields into the simulation's");
            if (put != null)
            {
                Program.Set(Loaded(put), "watched" + (facts ? "" : " seen"), "the fields it writes");
                var calls = Called(put);
                Program.Check(calls.Contains("IdentityWeave.PlaceOf(PlayerID)") && calls.Contains("IdentityWeave.Whole(IntPtr)"), "a player is written as its place: " + string.Join(" ", calls));
                Program.Check(!put.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newobj || i.OpCode.Code == Code.Newarr), "...making nothing");
            }
            Sends(seat, "Give", "Fixture.Seat_Give", "to count", true);
            Program.Check(Called(Method(seat, "Give")).Contains("IdentityWeave.PlaceOf(PlayerID)"), "a command's player is sent as its place");
        }

        // A character is stored as C#'s own and written as the match's, wherever it is held
        static void Letters(ModuleDefinition game, bool facts)
        {
            var sign = Class(game, "Sign");
            var fill = Method(sign, IdentityWeaver.FillName);
            Program.Check(fill != null, "Sign has its fill");
            if (fill != null)
            {
                Program.Set(Stored(fill), "letter word key at", "what Sign's fill stores");
                var calls = Called(fill);
                Program.Same(calls.Count(c => c == "IdentityWeave.Character(IntPtr)"), 4, "a field, a list's element and a struct's field are each C#'s character: " + string.Join(" ", calls.Distinct()));
                Program.Check(!calls.Contains("IdentityWeave.Stored(Object)"), "...and a list of characters is not offered to the runtime whole: " + string.Join(" ", calls.Distinct()));
                Program.Check(!fill.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newarr), "...nor boxed");
            }
            var put = Method(sign, IdentityWeaver.PutName);
            Program.Check(put != null && Called(put).Contains("IdentityWeave.Whole(IntPtr)"), "a [Local] character is written as the match's");
            Sends(sign, "Press", "Fixture.Sign_Press", "key then", true);
        }

        static void Rows(ModuleDefinition game, bool facts)
        {
            var tower = Class(game, "Tower");
            var fill = Method(tower, IdentityWeaver.FillName);
            Program.Check(fill != null, "Tower has its fill");
            if (fill != null)
            {
                // blueprint, the list owned (made where the object has none), and the struct's blueprint and discount;
                // of this machine's, not hovered, which no plain code reads, nor price, plain C#'s own (with no facts to
                // say so, price is stored)
                Program.Set(Stored(fill), "blueprint owned blueprint discount" + (facts ? "" : " price"), "what Tower's fill stores");
                var calls = Called(fill);
                // A list's element is read where the list had one there and where it is added
                Program.Same(calls.Count(c => c == "IdentityWeave.Row<Blueprint>(IntPtr)"), 4, "a field, a list's element and a struct's field are each the asset of its row: " + string.Join(" ", calls.Distinct()));
                Program.Check(!calls.Contains("IdentityWeave.Stored(Object)"), "...and a list of assets is not offered to the runtime whole: " + string.Join(" ", calls.Distinct()));
                Program.Check(calls.All(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal) || c.StartsWith("List`1.", StringComparison.Ordinal)), "...and nothing else is called: " + string.Join(" ", calls.Distinct()));
                Program.Check(!fill.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newarr), "...nor boxed");
            }
            // hovered is the [Local] field the simulation's code reads (0); price (1) is plain C#'s own, which only
            // the facts say (with none, each of its four writes is said)
            Program.Same(Bits(Method(tower, "Update")), facts ? "0" : "1 1 1 1 0", "the [Local] fields Tower.Update says it wrote");
            var put = Method(tower, IdentityWeaver.PutName);
            Program.Check(put != null, "Tower has the method that writes its [Local] fields into the simulation's");
            if (put != null)
            {
                Program.Set(Loaded(put), "hovered <Shine>k__BackingField" + (facts ? "" : " price"), "the fields it writes");
                var calls = Called(put);
                Program.Check(calls.Contains("IdentityWeave.RowOf<Blueprint>(!!0)") && calls.Contains("IdentityWeave.Whole(IntPtr)"), "an asset is written as its row's number, in the game's width: " + string.Join(" ", calls));
                Program.Check(!put.Body.Instructions.Any(i => i.OpCode.Code == Code.Box || i.OpCode.Code == Code.Newobj || i.OpCode.Code == Code.Newarr), "...making nothing");
            }
            Sends(tower, "Buy", "Fixture.Tower_Buy", "chosen count", true);
            Program.Check(Called(Method(tower, "Buy")).Contains("IdentityWeave.RowOf<Blueprint>(!!0)"), "a command's asset is sent as its row");
            // The ScriptableObject class itself is no simulated class: nothing is written into it
            var blueprint = Class(game, "Blueprint");
            Program.Check(Method(blueprint, IdentityWeaver.FillName) == null && Method(blueprint, IdentityWeaver.FillAnyName) == null && Marks(blueprint, "DisallowMultipleComponent").Count == 0,
                "the ScriptableObject class is left as it was");
        }

        // GetComponent<T>() and TryGetComponent<T>() of a simulated class are answered for the entity in plain code,
        // asked of a component or of a GameObject; what is Unity's own, what asks by a Type, and the simulation's own
        // code are as written
        static void Asking(ModuleDefinition game)
        {
            var launcher = Class(game, "Launcher");
            var update = Called(Method(launcher, "Update"));
            Program.Check(update.Contains("IdentityWeave.Get<Body>(Component)") && update.Contains("IdentityWeave.TryGet<Tag>(Component)"), "plain code's GetComponent of a simulated class is answered for the entity: " + string.Join(" ", update));
            Program.Check(!update.Any(c => c.StartsWith("Component.", StringComparison.Ordinal)), "...and nothing of it is left: " + string.Join(" ", update));
            var late = Called(Method(launcher, "LateUpdate"));
            Program.Check(late.Contains("IdentityWeave.Get<Body>(GameObject)") && late.Contains("IdentityWeave.TryGet<Tag>(GameObject)"), "...asked of a GameObject too: " + string.Join(" ", late));
            Program.Check(late.Contains("Component.GetComponent<Transform>()"), "GetComponent of what is Unity's own is as written: " + string.Join(" ", late));
            Program.Check(late.Contains("Component.GetComponent(Type)"), "GetComponent by a Type is as written: " + string.Join(" ", late));
            // Under the name the post-processor leaves a method the simulation runs (Hidden.cs)
            var recoil = Called(Method(launcher, IdentityMessages.Prefix + "Recoil"));
            Program.Check(recoil.Contains("Component.GetComponent<Body>()") && recoil.Contains("Component.GetComponent<PurrRigidbody>()") && !recoil.Any(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal)), "the simulation's own code is as written: " + string.Join(" ", recoil));

            // An Entity's own questions, which throw as the API has them: of a simulated class, the one on the
            // GameObject showing the entity; of a component that is a struct, its value
            var watcher = Class(game, "Watcher");
            var ask = Called(Method(watcher, "Ask"));
            Program.Set(ask.Where(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal)),
                "IdentityWeave.Get<Body>(Entity) IdentityWeave.Has<Body>(Entity) IdentityWeave.TryGet<Tag>(Entity) IdentityWeave.Read<Armor>(Entity) IdentityWeave.TryRead<Armor>(Entity) IdentityWeave.Has<Armor>(Entity)",
                "an Entity's questions in plain code are answered from the frame");
            Program.Check(!ask.Any(c => c.StartsWith("Identities.", StringComparison.Ordinal)), "...and none is left to throw: " + string.Join(" ", ask));
            // Of a type the method is handed, there is nothing to answer with until its caller names one
            var has = Called(Method(watcher, "Has"));
            Program.Check(has.Count == 1 && has[0] == "Identities.HasComponent<T>(Entity)", "a question of a type the method takes is as written: " + string.Join(" ", has));
        }

        // One class, internal, with one method Unity runs as the assembly loads, before any scene: each simulated
        // class said once, by its component's name
        static void Registration(ModuleDefinition game, bool facts)
        {
            var holder = game.GetType(IdentityWeaver.WovenSpace, IdentityWeaver.WovenType);
            Program.Check(holder != null && holder.IsNotPublic && holder.IsAbstract && holder.IsSealed, "the woven class is a static class of the assembly's own");
            if (holder == null) return;
            Program.Same(holder.Methods.Count, 1, "it has one method");
            var register = Method(holder, IdentityWeaver.WovenMethod);
            var marks = Marks(register, "RuntimeInitializeOnLoadMethodAttribute");
            Program.Same(marks.Count, 1, "Unity runs it as the assembly loads");
            // The attribute is found where Unity keeps it, which the assembly MonoBehaviour is in only forwards to
            if (marks.Count == 1) Program.Same(marks[0].AttributeType.Scope.Name, "UnityEngine.ScriptingModule", "...marked with the attribute where it is declared");
            // SubsystemRegistration: before any scene's objects wake
            if (marks.Count == 1) Program.Same(Convert.ToInt32(marks[0].ConstructorArguments[0].Value), 4, "...before any scene");
            Program.Check(register.IsStatic && !register.IsPublic, "it is static, and not for a game to call");
            var calls = Called(register);
            Program.Set(calls.Where(c => c.StartsWith("IdentityWeave.Class", StringComparison.Ordinal)), "IdentityWeave.Class<Kit>(String) IdentityWeave.Class<Body>(String) IdentityWeave.Class<Launcher>(String) IdentityWeave.Class<Tag>(String) IdentityWeave.Class<Puck>(String) IdentityWeave.Class<Quiet>(String) IdentityWeave.Class<Sourced>(String) IdentityWeave.Class<Lamp>(String) IdentityWeave.Class<Bell>(String) IdentityWeave.Class<Tower>(String) IdentityWeave.Class<Seat>(String) IdentityWeave.Class<Sign>(String)", "each class is said");
            var texts = Texts(register).ToList();
            Program.Check(texts.Contains(facts ? "Fixture.Calm.Quiet" : "Fixture.Quiet") && !texts.Contains(facts ? "Fixture.Quiet" : "Fixture.Calm.Quiet"), "a class's component is the facts' to name, and the lowering's rule's with none");
            // Launcher's plain code asks for Body and Tag, and Watcher's asks an Entity for them; and Body's reads
            // fields that refer to Launcher (partner, deep.aim, partners), which is handed over as its entity has it;
            // and Kit's reads one typed SimulatedIdentity, any class's
            Program.Same(calls.Count(c => c == "IdentityWeave.Asks(Type)"), 4, "each class plain code asks for, or reads a reference to, is said, once");
            Program.Same(calls.Count(c => c == "IdentityWeave.Reads(Type)"), 0, "what the assembly reads of its own classes is in their fills, not said");
            // Body's [Local] fields that can be sent, and that the assembly's plain code writes some
            const string clears = "IdentityWeave.Locals<Body>(String[]) IdentityWeave.Locals<Launcher>(String[]) IdentityWeave.Locals<Tower>(String[]) IdentityWeave.Locals<Seat>(String[]) IdentityWeave.Locals<Sign>(String[])";
            var sends = facts ? "IdentityWeave.Locals<Body>(String[]) IdentityWeave.Locals<Tower>(String[]) IdentityWeave.Locals<Seat>(String[]) IdentityWeave.Locals<Sign>(String[])" : clears;
            Program.Set(calls.Where(c => c.StartsWith("IdentityWeave.Locals", StringComparison.Ordinal)), clears + " " + sends, "each class with locals registers release, plus sends where needed");
            Program.Same(calls.Count(c => c == "IdentityWeave.Writes(Type)"), facts ? 4 : 5, "each class plain code writes a [Local] field of is said, once");
            Program.Check(texts.Contains("deep.inner.b") && texts.Contains("tuned.a") && !texts.Contains("deep") && !texts.Contains("names"), "a struct's values are said by their paths, and what isn't shown is not said");
        }

        // An assembly with no simulated class of its own says what its plain code reads of other assemblies' and
        // which it asks for, and nothing else is written into it
        static void Other(ModuleDefinition other, bool facts)
        {
            var holder = other.GetType(IdentityWeaver.WovenSpace, IdentityWeaver.WovenType);
            Program.Check(holder != null, "the other assembly has its registration");
            if (holder == null) return;
            var register = Method(holder, IdentityWeaver.WovenMethod);
            var calls = Called(register);
            Program.Same(calls.Count(c => c == "IdentityWeave.Reads(Type)"), 7, "each field of another assembly's class read is said, once");
            Program.Same(calls.Count(c => c == "IdentityWeave.Asks(Type)"), 2, "...and the class asked for, and the one a field read refers to");
            Program.Check(!calls.Any(c => c.StartsWith("IdentityWeave.Class", StringComparison.Ordinal)), "...and no class, having none");
            // A property is said by its own name, as its component has it
            Program.Set(Texts(register), "value unread Score mass partner customs names", "the fields said");
            // ...and the class a [Local] field of which it writes
            Program.Same(calls.Count(c => c == "IdentityWeave.Writes(Type)"), 1, "...and the class whose [Local] field it writes");
            Program.Set(register.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldtoken).Select(i => ((TypeReference)i.Operand).FullName), "Fixture.Quiet Fixture.Body Fixture.Body Fixture.Body Fixture.Tag Fixture.Body Fixture.Launcher Fixture.Body Fixture.Body Fixture.Body", "...of which classes");
            // `seen` (0) is read by the simulation's code and `counted` (2) is not, which the game assembly's facts
            // say: with none read, both are said. The property is written by its setter, in its own assembly.
            Program.Same(Bits(Method(other.GetType("Elsewhere", "Hud"), "Mark")), facts ? "0" : "0 2", "the [Local] fields of another assembly's class its code says it wrote");
            var hud = other.GetType("Elsewhere", "Hud");
            var update = Called(Method(hud, "Update"));
            Program.Check(update.Contains("IdentityWeave.Get<Tag>(Component)"), "its GetComponent of a simulated class is answered for the entity: " + string.Join(" ", update));
            Program.Same(hud.CustomAttributes.Count, 0, "a plain script is given no attribute");
            Program.Same(hud.Methods.Count(m => m.Name.StartsWith("<Purr>", StringComparison.Ordinal)), 0, "...and no fill");
        }
    }
}
