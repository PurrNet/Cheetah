// A simulated class's statics the simulation keeps, shown to plain C# (the package's IdentityWeaver.Statics.cs and
// PurrNet.Cheetah.Identity.Statics.cs). The fixture is two assemblies of its own: Weaver.Statics, whose Bank has a
// static of every kind with the facts the lowering would write of them, and Weaver.StaticsOther, a plain script that
// reads them from another assembly. What was written is read back, and then run against the stand-in for the running
// game, whose singleton is laid in another order than C#'s.

using System;
using System.Collections;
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
    static unsafe class Statics
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        const string Woven = "kept", Bare = "kept-bare";
        // Bank's statics plain C# can be shown, as the fill has them: the ones its own assembly's plain code reads
        // first (Fee through a property's code alone), a struct's each by its path
        const string Shown = "Money Interest Motto Climate Vault Main Rates.percent Rates.bonus Ledger Tiers Tiers[].percent Tiers[].bonus Guards Fee Flash Unread Silent";
        const int Read = 15;

        static Type Bank, Mint, Guard, Teller, Auditor;

        public static void Run()
        {
            var facts = Path.Combine(Program.Here, "kept-facts");
            foreach (var folder in new[] { Woven, Bare })
            {
                var path = Path.Combine(Program.Here, folder);
                if (Directory.Exists(path)) Directory.Delete(path, true);
                Directory.CreateDirectory(path);
            }
            var said = new List<WeaveMessage>();
            var saidOther = new List<WeaveMessage>();
            var saidBare = new List<WeaveMessage>();
            Program.Check(Program.Weave("Weaver.Statics", IdentityFacts.Read(facts, "Weaver.Statics"), Woven, said), "the statics' fixture is woven");
            Program.Check(Program.Weave("Weaver.StaticsOther", IdentityFacts.Read(facts, "Weaver.StaticsOther"), Woven, saidOther, null, IdentityFacts.Others(facts, "Weaver.StaticsOther")),
                "...and the assembly that reads them from elsewhere");
            Program.Check(Program.Weave("Weaver.Statics", null, Bare, saidBare), "...and the fixture with no facts");
            Program.Part("the statics' facts", () => Facts(facts));
            Program.Part("the statics' fill, written", () => Wrote(said, saidOther, saidBare));
            Program.Part("the statics' fill, run", Stored);
        }

        // ---- What the lowering says, read ----

        static void Facts(string folder)
        {
            var facts = IdentityFacts.Read(folder, "Weaver.Statics");
            var bank = facts.ByClass["Kept.Bank"];
            Program.Same(bank.StaticsOf, "Kept.BankStatics", "the singleton that keeps a class's statics");
            // A static plain C# keeps for itself (`Instance = this;` in an Awake Unity runs) is none to store
            Program.Same(string.Join(" ", bank.Statics.Select(s => s.Name + ":" + s.Key + ":" + s.Kind)),
                "Money:Money:state Interest:<Interest>k__BackingField:state Motto:Motto:state Climate:Climate:state Vault:Vault:state Main:Main:state Rates:Rates:state Ledger:Ledger:state"
                + " Tiers:Tiers:state Guards:Guards:state Fee:Fee:state Flash:Flash:local Unread:Unread:state Silent:Silent:state Odds:Odds:state", "a class's kept statics, but the ones plain C# keeps for itself");
            Program.Check(facts.ByClass["Kept.Guard"].StaticsOf == null && facts.ByClass["Kept.Guard"].Statics.Count == 0, "a class with no static kept has none");
            // Another assembly is told them too: its plain code may read them
            var others = IdentityFacts.Others(folder, "Weaver.StaticsOther");
            Program.Check(others.ByClass.Count == 0 && others.Of("Kept.Bank") != null && others.Of("Kept.Bank").Statics.Count == 15 && others.Of("Kept.Mint").StaticsOf == "Kept.MintStatics",
                "what another assembly's file says of its classes' statics");
            Program.Check(others.Of("Kept.Nothing") == null && facts.Of("Kept.Bank") == bank, "a class by its name: this assembly's, another's, or none");
            // A file from before statics were said, and one that says them otherwise, keeps none: nothing is half read
            var parsed = IdentityFacts.Parse("{\"identities\":[{\"name\":\"A\",\"class\":\"A\"},{\"name\":\"B\",\"class\":\"B\",\"statics\":{\"fields\":[{\"name\":\"x\",\"key\":\"x\",\"kind\":\"state\"}]}},"
                                             + "{\"name\":\"C\",\"class\":\"C\",\"statics\":{\"singleton\":\"CStatics\",\"fields\":[{\"name\":\"x\"},7,{\"name\":\"y\",\"key\":\"y\",\"kind\":\"state\",\"plain\":false}]}}]}");
            Program.Check(parsed.ByClass["A"].StaticsOf == null && parsed.ByClass["B"].StaticsOf == null && parsed.ByClass["B"].Statics.Count == 0, "statics said with no singleton are none");
            Program.Same(string.Join(" ", parsed.ByClass["C"].Statics.Select(s => s.Name)), "y", "a static said with no field of C# is left out, and one that isn't plain C#'s is kept");
        }

        // ---- What was written ----

        static MethodDefinition Method(TypeDefinition type, string name) => type.Methods.FirstOrDefault(m => m.Name == name);

        // The statics of `of` a method names with one of `codes`, each once, in the order it first does
        static IEnumerable<string> Named(MethodDefinition method, string of, params Code[] codes)
        {
            return method.Body.Instructions.Where(i => codes.Contains(i.OpCode.Code) && i.Operand is FieldReference f && f.DeclaringType.FullName == of)
                .Select(i => ((FieldReference)i.Operand).Name).Distinct();
        }

        static void Wrote(List<WeaveMessage> said, List<WeaveMessage> saidOther, List<WeaveMessage> saidBare)
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, Woven));
            resolver.AddSearchDirectory(Program.Here);
            var read = new ReaderParameters { AssemblyResolver = resolver };
            using var before = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Statics.dll"), read);
            using var after = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, Woven, "Weaver.Statics.dll"), read);
            using var otherBefore = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.StaticsOther.dll"), read);
            using var other = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, Woven, "Weaver.StaticsOther.dll"), read);
            using var bare = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, Bare, "Weaver.Statics.dll"), read);

            var bank = after.MainModule.GetType("Kept.Bank");
            var fill = Method(bank, IdentityWeaver.FillStaticsName);
            Program.Check(fill != null, "a class with kept statics is written their fill");
            if (fill == null) return;
            Program.Check(fill.IsStatic && fill.IsAssembly && fill.ReturnType.FullName == "System.Void"
                          && string.Join(", ", fill.Parameters.Select(p => p.ParameterType.FullName)) == "System.IntPtr, System.IntPtr, System.Int32[]", "...static, the assembly's own, taking the singleton's value, its local fields and the places");
            // Each static the simulation keeps and plain C# can be shown, whoever reads it: another assembly's plain
            // code may, and can add nothing to this class. A struct's values are stored through its address.
            Program.Set(Named(fill, "Kept.Bank", Code.Stsfld), "Money <Interest>k__BackingField Motto Climate Vault Main Ledger Tiers Guards Fee Flash Unread Silent", "the statics the fill stores");
            Program.Set(Named(fill, "Kept.Bank", Code.Ldsflda), "Rates", "...and the struct it stores the values of");
            Program.Set(Named(fill, "Kept.Rate", Code.Stfld), "percent bonus", "...each by its own field");
            // Not one of a kind plain C# can't be shown, not plain C#'s own, not one the simulation doesn't keep
            Program.Check(!fill.Body.Instructions.Any(i => i.Operand is FieldReference f && (f.Name == "Odds" || f.Name == "Instance" || f.Name == "Mine")), "what is not the match's to show is not touched");
            // The match's values before this machine's, the read ones first within each: where `at` has each
            Program.Same(string.Join(" ", Named(fill, "Kept.Bank", Code.Stsfld, Code.Ldsflda)),
                "Money <Interest>k__BackingField Motto Climate Vault Main Rates Ledger Tiers Guards Fee Unread Silent Flash", "the order the fill stores them in");
            // ...and a list of structs' element's values each from theirs, as the element is written over and as one is added
            Program.Same(fill.Body.Instructions.Count(i => i.OpCode.Code == Code.Ldelem_I4), 19, "each value is stored from its own place of `at`, which a negative one says to leave");
            // A class none of whose kept statics its own assembly reads is written one too; one with none kept, and
            // a plain script, are not
            Program.Check(Method(after.MainModule.GetType("Kept.Mint"), IdentityWeaver.FillStaticsName) != null, "a class whose statics another assembly may read is written a fill");
            Program.Check(Method(after.MainModule.GetType("Kept.Guard"), IdentityWeaver.FillStaticsName) == null && Method(after.MainModule.GetType("Kept.Teller"), IdentityWeaver.FillStaticsName) == null,
                "a class with no static kept is written none");

            // Plain C# is as it was compiled: it reads the C# static itself, and nothing is put in its way
            foreach (var name in new[] { "Update", "Lacking" })
            {
                var was = Method(before.MainModule.GetType("Kept.Teller"), name);
                var now = Method(after.MainModule.GetType("Kept.Teller"), name);
                Program.Check(now != null && string.Join("\n", now.Body.Instructions.Select(i => i.OpCode + " " + (i.Operand is Instruction ? "" : i.Operand))) == string.Join("\n", was.Body.Instructions.Select(i => i.OpCode + " " + (i.Operand is Instruction ? "" : i.Operand))),
                    $"Teller.{name}, plain code that reads statics, is as it was compiled");
            }
            Program.Check(Named(Method(after.MainModule.GetType("Kept.Teller"), "Update"), "Kept.Bank", Code.Ldsfld).Contains("Money"), "...reading the static itself");
            var auditor = Method(other.MainModule.GetType("KeptElsewhere.Auditor"), "Update");
            Program.Same(auditor.Body.Instructions.Count, Method(otherBefore.MainModule.GetType("KeptElsewhere.Auditor"), "Update").Body.Instructions.Count, "another assembly's plain code is as it was compiled too");

            // What is said as each assembly loads: a class's statics with their fill, and another assembly's reads
            var statics = "PurrNet.Cheetah.IdentityStatic";
            var registered = Method(after.MainModule.GetType("PurrNet.Cheetah.Woven.Identities"), "Register");
            Program.Same(registered.Body.Instructions.Count(i => i.Operand is MethodReference m && m.DeclaringType.FullName == statics && m.Name == "Class"), 2, "each class's statics are said as its assembly loads");
            Program.Set(registered.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldftn && i.Operand is MethodReference m && m.Name == IdentityWeaver.FillStaticsName).Select(i => ((MethodReference)i.Operand).DeclaringType.Name),
                "Bank Mint", "...with their fills");
            Program.Check(!registered.Body.Instructions.Any(i => i.Operand is MethodReference m && m.DeclaringType.FullName == statics && m.Name == "Reads"), "an assembly's reads of its own classes' statics are in what it says of the class");
            var elsewhere = other.MainModule.GetType("PurrNet.Cheetah.Woven.Identities");
            Program.Check(elsewhere != null, "an assembly that reads another's kept statics says so as it loads");
            if (elsewhere != null)
            {
                Program.Set(Method(elsewhere, "Register").Body.Instructions.Where(i => i.Operand is MethodReference m && m.DeclaringType.FullName == statics && m.Name == "Reads").Select(i => i.Previous.Operand as string),
                    "Unread Money Rates", "the statics of another assembly's class its plain code reads: not one the simulation doesn't keep, not plain C#'s own, not one it isn't shown");
                Program.Check(!other.MainModule.GetTypes().Any(t => Method(t, IdentityWeaver.FillStaticsName) != null), "...and is written no fill: the class's own assembly has it");
            }

            // A static of a kind plain C# isn't shown: said where it is read, once an assembly, with what it is
            Program.Same(said.Count, 1, "what is said of the statics' fixture" + Program.Told(said));
            Program.Same(saidOther.Count, 1, "...and of the assembly that reads them" + Program.Told(saidOther));
            foreach (var (told, file, line) in new[] { (said, "Bank.cs", 118), (saidOther, "Auditor.cs", 25) })
            {
                var found = told.FirstOrDefault(m => m.Text.Contains("Bank.Odds is a simulated static"));
                Program.Check(found != null && !found.Error && found.Text.Contains("Plain C# only sees its declared value here") && found.Text.Contains("lists of lists")
                              && found.Text.Contains("Keep what plain C# needs in a static of a supported type"), $"a static plain C# isn't shown is said, with what it is and what to write" + Program.Told(told));
                Program.Check(found != null && found.File != null && found.File.EndsWith(file, StringComparison.Ordinal) && found.Line == line && found.Column > 0,
                    $"...at {file}({line})" + Program.Told(told));
            }

            // With no facts nothing says which statics the simulation keeps: none is stored, and nothing is said of one
            Program.Check(!bare.MainModule.GetTypes().Any(t => Method(t, IdentityWeaver.FillStaticsName) != null), "with no facts no static is stored");
            Program.Check(!saidBare.Any(m => m.Text.Contains("static")), "...and nothing is said of one" + Program.Told(saidBare));
        }

        // ---- What was written, run ----

        static object Static(Type type, string field) => type.GetField(field, Any).GetValue(null);

        static void Static(Type type, string field, object value) => type.GetField(field, Any).SetValue(null, value);

        static void Register(Assembly assembly)
        {
            assembly.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
        }

        static Sim.SimulatedIdentity Showing(Host host, Type type, ulong birth, ulong lineage)
        {
            var one = (Sim.SimulatedIdentity)Activator.CreateInstance(type);
            one.shown = new Sim.Entity(birth, lineage);
            host.Shown[one.shown] = new[] { one };
            return one;
        }

        static void Stored()
        {
            var context = new WovenContext(Path.Combine(Program.Here, Woven));
            var game = context.LoadFromAssemblyPath(Path.Combine(Program.Here, Woven, "Weaver.Statics.dll"));
            var other = context.LoadFromAssemblyPath(Path.Combine(Program.Here, Woven, "Weaver.StaticsOther.dll"));
            Bank = game.GetType("Kept.Bank", true);
            Mint = game.GetType("Kept.Mint", true);
            Guard = game.GetType("Kept.Guard", true);
            Teller = game.GetType("Kept.Teller", true);
            Auditor = other.GetType("KeptElsewhere.Auditor", true);

            // ---- Said as the assemblies load ----
            Program.Same(Sim.IdentityStatic.All.Count, 0, "assemblies whose facts say no static (the fixture's game) said none");
            var version = Sim.IdentityWeave.Version;
            Register(game);
            Program.Set(Sim.IdentityStatic.All.Select(s => s.Type.Name), "Bank Mint", "the classes whose statics the simulation keeps, said");
            Program.Check(Sim.IdentityWeave.Version != version, "...which the runtime is told has moved");
            // Unity runs it again as Play starts with the statics of the last Play kept: said once all the same
            version = Sim.IdentityWeave.Version;
            Register(game);
            Program.Check(Sim.IdentityStatic.All.Count == 2 && Sim.IdentityWeave.Version == version, "said again, the same ones, and nothing has moved");
            var bank = Sim.IdentityStatic.Of[Bank];
            var mint = Sim.IdentityStatic.Of[Mint];
            Program.Same(bank.Component, "Kept.BankStatics", "the singleton that keeps Bank's statics");
            Program.Same(string.Join(" ", bank.Fields), Shown, "Bank's statics plain C# can be shown, the ones its assembly reads first");
            Program.Same(bank.Read, Read, "...how many of them it reads");
            // A value's bytes in C# and its kind, as a field's: 0 the same bytes, 1 an enum, 2 text, 4 a reference;
            // 16 more for a list of them, 32 more for one of this machine's
            Program.Same(string.Join(" ", bank.Sizes.Zip(bank.Kinds, (size, kind) => size + "/" + kind)), "4/0 4/0 0/2 1/1 12/0 16/4 4/0 4/0 4/16 0/23 4/0 4/0 16/20 4/0 4/32 4/0 4/0", "...their bytes and kinds");
            Program.Check(mint.Component == "Kept.MintStatics" && mint.Read == 0 && string.Join(" ", mint.Fields) == "Coins", "a class whose statics its own assembly doesn't read");
            Program.Check(!Sim.IdentityWeave.All.Any(c => c is Sim.IdentityStatics), "a class's statics are none of the classes the frame goes through");
            Program.Same(Sim.IdentityStatic.ReadElsewhere.Count, 0, "the statics' assembly reads no other's");
            Register(other);
            Program.Set(Sim.IdentityStatic.ReadElsewhere.Select(r => r.Item1.Name + "." + r.Item2), "Bank.Unread Bank.Money Bank.Rates", "what the other assembly's plain code reads of them");
            Program.Check(Sim.IdentityWeave.Version != version, "...which the runtime is told has moved");
            version = Sim.IdentityWeave.Version;
            Register(other);
            Program.Check(Sim.IdentityStatic.ReadElsewhere.Count == 3 && Sim.IdentityWeave.Version == version, "said again, the same");

            // ---- The running game: the singleton, its local fields and the struct, none in C#'s order ----
            using var host = new Host();
            host.Types.Add(new Laid("Kept.BankStatics", "singleton", 104, "Kept.BankStatics.local")
                .With("Main", 0, 16, "entity").With("Vault", 16, 12, "float").With("Silent", 28, 4, "int").With("Rates", 32, 8, "struct", "Kept.Rate")
                .With("Ledger", 40, 8, "list", null, 4).With("Guards", 48, 8, "list", null, 16).With("Motto", 56, 8, "text").With("Climate", 64, 4, "enum")
                .With("Unread", 68, 4, "int").With("Interest", 72, 4, "float").With("Money", 76, 4, "int").With("Fee", 80, 4, "int").With("Odds", 88, 8, "map")
                .With("Tiers", 96, 8, "list", "Kept.Rate", 8));
            host.Types.Add(new Laid("Kept.BankStatics.local", "local", 8).With("Flash", 4, 4, "int"));
            host.Types.Add(new Laid("Kept.Rate", "struct", 8).With("bonus", 0, 4, "float").With("percent", 4, 4, "int"));
            Sim.IdentityHost.Current = host;
            var laid = host.Named("Kept.BankStatics");
            var rate = host.Named("Kept.Rate");
            var none = new HashSet<(Type, string)>();
            var value = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            var local = (byte*)Marshal.AllocHGlobal(16);
            var lists = (byte*)Marshal.AllocHGlobal(128);
            try
            {
                // ---- Found: a place for each static the class's own assembly reads, and for no other ----
                bank.Find(host, none);
                Program.Same(bank.Schema, host.Index("Kept.BankStatics"), "the singleton is found in the running game");
                Program.Check(bank.Size == 104 && bank.Local == host.Index("Kept.BankStatics.local") && bank.LocalSize == 8, "...with its bytes, and its local fields");
                Program.Same(bank.Filling, 1, "a class whose statics are read is stored");
                Program.Check(bank.FillsLocal && bank.FillsHeld && bank.FillsOthers, "...and what its fill reads beside the singleton is known: local fields, texts and lists, which object shows an entity");
                Program.Check(bank.At.Take(Read).All(at => at >= 0) && bank.At[Read] == -1 && bank.At[Read + 1] == -1, "a place is found for each static the assembly reads, and for no other");
                Program.Same(bank.At[0], laid.At("Money"), "a value's place is where the game has it");
                Program.Same(bank.At[3], laid.At("Climate") | 4 << 24, "an enum's with the width the game has it in");
                Program.Same(bank.At[6], laid.At("Rates") + rate.At("percent"), "a struct's value where the game's struct has it");
                Program.Same(bank.At[12], laid.At("Guards") | 16 << 24, "a list's with its elements' bytes");
                Program.Check(bank.At[9] == (laid.At("Tiers") | 8 << 24) && bank.At[10] == rate.At("percent") && bank.At[11] == rate.At("bonus"), "a list of structs' with its elements' bytes, and each element's values where the game's element has them");
                Program.Same(bank.At[14], host.Named("Kept.BankStatics.local").At("Flash"), "this machine's among the local fields");
                Program.Same(host.Said.Count, 0, "nothing is said of a game laid as C# has it" + string.Join("\n", host.Said));

                // ---- Stored ----
                new Span<byte>(value, laid.Size + 8).Fill(0xEE);
                new Span<byte>(local, 16).Fill(0xEE);
                new Span<byte>(lists, 128).Fill(0xDD);
                var main = Showing(host, Bank, 5, 6);
                var first = Showing(host, Guard, 7, 8);
                var second = Showing(host, Guard, 9, 10);
                *(int*)(value + laid.At("Money")) = 250;
                *(float*)(value + laid.At("Interest")) = 0.5f;
                *(int*)(value + laid.At("Motto")) = 3;
                host.Texts[3] = "in gold we trust";
                *(int*)(value + laid.At("Climate")) = 2;
                *(UnityEngine.Vector3*)(value + laid.At("Vault")) = new UnityEngine.Vector3 { x = 1, y = 2, z = 3 };
                *(ulong*)(value + laid.At("Main")) = 5;
                *(ulong*)(value + laid.At("Main") + 8) = 6;
                *(float*)(value + laid.At("Rates") + rate.At("bonus")) = 1.5f;
                *(int*)(value + laid.At("Rates") + rate.At("percent")) = 7;
                // Ledger: three ints
                *(int*)(value + laid.At("Ledger")) = 4;
                *(int*)lists = 11;
                *(int*)(lists + 4) = 12;
                *(int*)(lists + 8) = 13;
                host.Lists[4] = ((IntPtr)lists, 12);
                // Guards: the first, an entity nothing shows, the second
                *(int*)(value + laid.At("Guards")) = 5;
                var guards = (ulong*)(lists + 16);
                guards[0] = 7; guards[1] = 8;
                guards[2] = 99; guards[3] = 98;
                guards[4] = 9; guards[5] = 10;
                host.Lists[5] = ((IntPtr)guards, 48);
                // Tiers: two of the game's own structs, laid out otherwise than C#
                *(int*)(value + laid.At("Tiers")) = 6;
                *(float*)(lists + 64) = 0.25f; *(int*)(lists + 68) = 3;
                *(float*)(lists + 72) = 0.75f; *(int*)(lists + 76) = 4;
                host.Lists[6] = ((IntPtr)(lists + 64), 16);
                *(int*)(value + laid.At("Fee")) = 4;
                *(int*)(value + laid.At("Unread")) = 5;
                *(int*)(value + laid.At("Silent")) = 6;
                *(int*)(local + 4) = 9;
                // As the scripts left them: what is not stored stays so
                Static(Bank, "Unread", 71);
                Static(Bank, "Silent", 72);
                Static(Bank, "Instance", main);
                var odds = Static(Bank, "Odds");
                var ledger = Static(Bank, "Ledger");
                Program.Check(Static(Bank, "Guards") == null && (int)Static(Bank, "Money") == 100, "before a frame stores them the statics are as they were declared");

                bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Same((int)Static(Bank, "Money"), 250, "a number is the match's");
                Program.Same((float)Bank.GetProperty("Interest", Any).GetValue(null), 0.5f, "a property's");
                Program.Same((string)Static(Bank, "Motto"), "in gold we trust", "a text");
                Program.Same(Static(Bank, "Climate").ToString(), "Asleep", "an enum the game has wider than C#");
                var vault = (UnityEngine.Vector3)Static(Bank, "Vault");
                Program.Check(vault.x == 1 && vault.y == 2 && vault.z == 3, "a vector");
                Program.Check(ReferenceEquals(Static(Bank, "Main"), main), "a reference is the class on the object that shows the entity");
                var rates = Static(Bank, "Rates");
                Program.Check((int)rates.GetType().GetField("percent").GetValue(rates) == 7 && (float)rates.GetType().GetField("bonus").GetValue(rates) == 1.5f, "a struct's values, each from where the game has it");
                Program.Check(ReferenceEquals(Static(Bank, "Ledger"), ledger) && ((List<int>)ledger).SequenceEqual(new[] { 11, 12, 13 }), "a list is filled where it is");
                var tiers = ((IEnumerable)Static(Bank, "Tiers"))?.Cast<object>().Select(t => t.GetType().GetField("percent").GetValue(t) + "/" + t.GetType().GetField("bonus").GetValue(t));
                Program.Same(tiers == null ? "(none)" : string.Join(" ", tiers), "3/0.25 4/0.75", "a static list of the game's own structs, each element's values from where the game has them");
                var guarding = (IList)Static(Bank, "Guards");
                Program.Check(guarding != null && guarding.Count == 3 && ReferenceEquals(guarding[0], first) && guarding[1] == null && ReferenceEquals(guarding[2], second),
                    "a list of references the class left null is made, with null for an entity nothing shows");
                Program.Same((int)Static(Bank, "Fee"), 4, "a static read through a property's code alone");
                Program.Same((int)Static(Bank, "Flash"), 9, "this machine's, from the local fields");
                Program.Check((int)Static(Bank, "Unread") == 71 && (int)Static(Bank, "Silent") == 72, "a static no plain code of the assembly reads is left as it was");
                Program.Check(ReferenceEquals(Static(Bank, "Instance"), main) && ReferenceEquals(Static(Bank, "Odds"), odds) && (int)Static(Bank, "Mine") == 3, "...and so is what is not the match's to show");

                // Plain C# reads them as written
                var teller = Activator.CreateInstance(Teller);
                Teller.GetMethod("Update", Any).Invoke(teller, null);
                object Told(string field) => Teller.GetField(field, Any).GetValue(teller);
                Program.Check((int)Told("money") == 250 && (float)Told("interest") == 0.5f && (string)Told("motto") == "in gold we trust" && Told("climate").ToString() == "Asleep"
                              && ReferenceEquals(Told("main"), main) && (int)Told("percent") == 7 && (float)Told("bonus") == 1.5f && (int)Told("entries") == 3 && ReferenceEquals(Told("guards"), guarding)
                              && (int)Told("flash") == 9 && (int)Told("mine") == 3 && ReferenceEquals(Told("instance"), main), "a plain script's Update reads the match's values from the statics themselves");
                Program.Same((float)Told("gain"), 250 * 0.5f + 4, "...and so does a property with code it calls");

                // ---- Another frame ----
                var motto = Static(Bank, "Motto");
                *(int*)(value + laid.At("Money")) = 251;
                *(int*)(value + laid.At("Climate")) = 1;
                *(int*)lists = 20;
                *(int*)(lists + 4) = 21;
                host.Lists[4] = ((IntPtr)lists, 8);
                guards[0] = 9; guards[1] = 10;
                host.Lists[5] = ((IntPtr)guards, 16);
                *(ulong*)(value + laid.At("Main")) = 0;
                *(ulong*)(value + laid.At("Main") + 8) = 0;
                bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Check((int)Static(Bank, "Money") == 251 && Static(Bank, "Climate").ToString() == "Angry", "a later frame's values are stored over the last");
                Program.Check(ReferenceEquals(Static(Bank, "Motto"), motto), "a text that says the same is the string it was");
                Program.Check(ReferenceEquals(Static(Bank, "Ledger"), ledger) && ((List<int>)ledger).SequenceEqual(new[] { 20, 21 }), "a list that got shorter is the same list, shorter");
                Program.Check(ReferenceEquals(Static(Bank, "Guards"), guarding) && guarding.Count == 1 && ReferenceEquals(guarding[0], second), "...a list of references too, once it is made");
                Program.Check(Static(Bank, "Main") == null, "a reference to no entity is null");
                // A frame whose values are the last one's makes nothing
                var looked = host.Looked;
                for (var i = 0; i < 16; i++) bank.Fill((IntPtr)value, (IntPtr)local);
                var made = GC.GetAllocatedBytesForCurrentThread();
                for (var i = 0; i < 200; i++) bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Same(GC.GetAllocatedBytesForCurrentThread() - made, 0L, "storing a frame's statics makes nothing");
                Program.Same(host.Looked, looked, "...and looks up no object for a reference that names the same entity still");

                // A frame with no local fields for the singleton leaves this machine's as they were, and stores the rest
                *(int*)(local + 4) = 10;
                *(int*)(value + laid.At("Money")) = 252;
                bank.Fill((IntPtr)value, IntPtr.Zero);
                Program.Check((int)Static(Bank, "Money") == 252 && (int)Static(Bank, "Flash") == 9, "with no local fields this frame, this machine's statics keep what they had");
                *(int*)(value + laid.At("Money")) = 253;
                bank.Fill(IntPtr.Zero, (IntPtr)local);
                Program.Check((int)Static(Bank, "Money") == 252 && (int)Static(Bank, "Flash") == 10, "...and with no value, the match's do");

                // ---- What another assembly's plain code reads is stored too, and nothing more ----
                bank.Find(host, Sim.IdentityStatic.ReadElsewhere);
                Program.Check(bank.Filling == 1 && bank.At[Read] == laid.At("Unread") && bank.At[Read + 1] == -1, "a static another assembly reads is given its place, and one nobody reads none");
                bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Check((int)Static(Bank, "Unread") == 5 && (int)Static(Bank, "Silent") == 72, "...and is stored");
                var auditor = Activator.CreateInstance(Auditor);
                Auditor.GetMethod("Update", Any).Invoke(auditor, null);
                Program.Check((int)Auditor.GetField("unread").GetValue(auditor) == 5 && (int)Auditor.GetField("money").GetValue(auditor) == 253 && (float)Auditor.GetField("bonus").GetValue(auditor) == 1.5f
                              && (int)Auditor.GetField("mine").GetValue(auditor) == 3 && ReferenceEquals(Auditor.GetField("instance").GetValue(auditor), main), "another assembly's plain script reads the match's values as written");

                // ---- A static the game has otherwise than the scripts is stored nowhere, said once; the rest are stored ----
                Static(Bank, "Money", 1000);
                void Alone(string what, string field, string says, Action change, Action back)
                {
                    host.Said.Clear();
                    change();
                    bank.Find(host, none);
                    back();
                    var index = Array.IndexOf(bank.Fields, field);
                    Program.Check(bank.Filling == 1 && bank.At[index] == -1, $"{what}: that static isn't stored, but the class is");
                    Program.Check(bank.At.Take(Read).Where((at, i) => i != index).All(at => at != -1), $"{what}: every other static the assembly reads keeps its place");
                    Program.Check(host.Said.Count == 1 && host.Said[0].Contains(says) && host.Said[0].Contains("its other statics are the match's") && host.Said[0].Contains("build it again") && host.Said[0].Contains("a static of a kind plain C# is shown"),
                        $"{what} is said once, with `{says}`, what the others are and what to do: {string.Join(" | ", host.Said)}");
                }
                var money = laid.Fields.FindIndex(f => f.Name == "Money");
                var was = laid.Fields[money];
                Alone("a static the game has in other bytes", "Money", "Kept.Bank.Money, a static, is 4 bytes in C#, but the running game has it as int of 8 bytes",
                    () => laid.Fields[money] = (was.Name, was.Offset, 8, was.Kind), () => laid.Fields[money] = was);
                // The other statics are stored from that frame; Money keeps what plain C# had
                *(int*)(value + laid.At("Money")) = 260;
                *(int*)(value + laid.At("Fee")) = 41;
                bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Check((int)Static(Bank, "Money") == 1000 && (int)Static(Bank, "Fee") == 41, "the static the game has otherwise keeps its value, and the class's others are the match's");
                Alone("a static the game has past the singleton's end", "Money", "Kept.Bank.Money, a static, is outside the running game's `Kept.BankStatics` (4 bytes at 102, of 104)",
                    () => laid.Fields[money] = (was.Name, 102, 4, was.Kind), () => laid.Fields[money] = was);
                Alone("a static the game hasn't", "Money", "Kept.Bank.Money, a static, isn't a field of the running game's `Kept.BankStatics`",
                    () => laid.Fields[money] = ("Cash", was.Offset, 4, was.Kind), () => laid.Fields[money] = was);
                Alone("a [Local] static in a game that keeps none", "Flash", "Kept.Bank.Flash, a static, is [Local] in C#, but the running game's `Kept.BankStatics` has no local fields",
                    () => laid.Local = null, () => laid.Local = "Kept.BankStatics.local");
                // A struct's statics fail together: one of its values laid otherwise leaves every value of it
                var percent = rate.Fields.FindIndex(f => f.Name == "percent");
                var wasPercent = rate.Fields[percent];
                host.Said.Clear();
                rate.Fields[percent] = (wasPercent.Name, wasPercent.Offset, 8, wasPercent.Kind);
                bank.Find(host, none);
                rate.Fields[percent] = wasPercent;
                Program.Check(bank.Filling == 1 && bank.Fields.Select((f, i) => (f, i)).Where(p => p.f.StartsWith("Rates", StringComparison.Ordinal) || p.f.StartsWith("Tiers", StringComparison.Ordinal)).All(p => bank.At[p.i] == -1)
                              && bank.At[Array.IndexOf(bank.Fields, "Money")] != -1, "a struct laid otherwise leaves every value of each static of it, and the class's others are stored");
                Program.Same(host.Said.Count, 2, "...each static of it said once: " + string.Join(" | ", host.Said));

                // ---- A game without the class's singleton stores none, and says why once ----
                void Refused(string what, string says, Action change, Action back)
                {
                    host.Said.Clear();
                    change();
                    bank.Find(host, none);
                    back();
                    Program.Check(bank.Filling == 0 && bank.At.All(at => at == -1), $"{what}: none of the class's statics is stored");
                    Program.Check(host.Said.Count == 1 && host.Said[0].Contains(says) && host.Said[0].Contains("Build the game again"), $"{what} is said once, with `{says}`: {string.Join(" | ", host.Said)}");
                }
                Refused("a game with no such singleton", "the running game has no singleton `Kept.BankStatics` for Kept.Bank's statics", () => laid.Name = "Kept.Gone", () => laid.Name = "Kept.BankStatics");
                Refused("a game that has the name as a component", "the running game has no singleton `Kept.BankStatics`", () => laid.What = "component", () => laid.What = "singleton");
                // (the runtime calls no fill of a class it stores none of; one called all the same has no place to read)
                *(int*)(local + 4) = 11;
                bank.Fill((IntPtr)value, (IntPtr)local);
                Program.Check((int)Static(Bank, "Money") == 1000 && (int)Static(Bank, "Flash") == 10, "a class whose statics aren't stored keeps what plain C# last had");

                // ---- Nothing is looked for, and nothing said, where no plain code reads a static of the class ----
                host.Said.Clear();
                mint.Find(host, none);
                Program.Check(mint.Filling == 0 && mint.Schema == -1 && host.Said.Count == 0, "a class none of whose statics is read is not looked for in the game" + string.Join(" | ", host.Said));
                var coins = new HashSet<(Type, string)> { (Mint, "Coins") };
                mint.Find(host, coins);
                Program.Check(mint.Filling == 0 && host.Said.Count == 1 && host.Said[0].Contains("no singleton `Kept.MintStatics`"), "...and is, once another assembly reads one: a game without it is said");
                host.Types.Add(new Laid("Kept.MintStatics", "singleton", 8).With("Coins", 4, 4, "int"));
                host.Said.Clear();
                mint.Find(host, coins);
                Program.Check(mint.Filling == 1 && !mint.FillsLocal && !mint.FillsHeld && !mint.FillsOthers && mint.At[0] == 4 && host.Said.Count == 0, "a class read from elsewhere alone is stored, from its value alone");
                *(int*)(value + 4) = 44;
                mint.Fill((IntPtr)value, IntPtr.Zero);
                Program.Same((int)Static(Mint, "Coins"), 44, "...by the fill its own assembly was written");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)value);
                Marshal.FreeHGlobal((IntPtr)local);
                Marshal.FreeHGlobal((IntPtr)lists);
                Sim.IdentityHost.Current = null;
            }
        }
    }
}
