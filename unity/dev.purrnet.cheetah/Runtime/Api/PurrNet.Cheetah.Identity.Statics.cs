// A simulated class's statics in Unity. A static the simulation's code uses is the match's: one value in a singleton
// the lowering declares for the class (`CoinStatics`).
// Plain C# goes on reading the C# static itself (`Coin.Collected` in a HUD's Update), so the package stores the
// match's value into it: the post-processor writes one fill into the class and says it here as the assembly loads
// (Editor/CodeGen/IdentityWeaver.Statics.cs), and the runtime calls it in a frame where the singleton's value is
// another than the one last stored (Runtime/CSharp/PurrIdentities.Statics.cs). Nothing is asked of the match, and
// nothing runs, for a class none of whose statics plain code reads.

using System;
using System.Collections.Generic;
using System.ComponentModel;

namespace PurrNet.Cheetah
{
    /// <summary>Copies a frame's values into a simulated class's static fields. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityFillStatics(IntPtr value, IntPtr local, int[] at);

    // What the post-processor found of one class's kept statics, and where the running game has them: the values by
    // their names in the singleton (IdentityClass.Fields, a struct's each by its path), the first `Read` the ones the
    // class's own assembly reads in plain code. A class with one row and no instances: it is in none of
    // IdentityWeave's lists, and the frame's pass over the classes never sees it.
    internal sealed class IdentityStatics : IdentityClass
    {
        internal IdentityFillStatics Stores;

        internal override void Room(int count)
        {
        }

        internal override void Fill()
        {
        }

        internal override void Fill(int[] slots, int count)
        {
        }

        internal override void Put(SimulatedIdentity one, IntPtr bytes, ulong wrote)
        {
        }

        // The statics stored from the singleton's value, and from its local fields where it has some this frame
        internal void Fill(IntPtr value, IntPtr local)
        {
            Stores(value, local, At);
        }

        // Finds the singleton in the running game, and each static some plain code reads: `Filling` is 1 where one
        // is stored. A static the game has otherwise than C# (a build older than the scripts) is stored nowhere and
        // said once, every value of it, as a class's field is (IdentityClass.Resolve); the class's other statics are
        // still stored (the fill tests each place). Nothing is read past the value's end.
        // Where no plain code reads a static of the class, nothing is looked for and nothing is said.
        internal void Find(IdentityHost host, HashSet<(Type, string)> readElsewhere)
        {
            Schema = Local = -1;
            Filling = 0;
            FillsLocal = FillsHeld = FillsOthers = false;
            At ??= new int[Fields.Length];
            for (var i = 0; i < At.Length; i++) At[i] = -1;
            var any = Read > 0;
            for (var i = Read; !any && i < Fields.Length; i++) any = readElsewhere.Contains((Type, Top(Fields[i])));
            if (!any) return;
            var type = host.TypeNamed(Component, out Size, out var what);
            if (type < 0 || what != "singleton")
            {
                host.Say($"Purr: the running game has no singleton `{Component}` for {Type.FullName}'s statics, so plain C# reads their declared values. Build the game again (see the Console if it fails).", null);
                return;
            }
            Schema = type;
            Local = host.LocalOf(type, out LocalSize);
            bool local = false, held = false, others = false, stored = false, saidNoLocal = false;
            HashSet<string> failed = null;
            for (var i = 0; i < Fields.Length; i++)
            {
                var top = Top(Fields[i]);
                if (i >= Read && !readElsewhere.Contains((Type, top))) continue;
                if (failed != null && failed.Contains(top)) continue;
                var why = Place(host, Fields[i], Sizes[i], Kinds[i], out At[i]);
                if (why != null)
                {
                    // That static alone isn't stored, every value of it (a struct half this frame's is no value the
                    // match had): the fill leaves each value whose place is -1
                    (failed ??= new HashSet<string>()).Add(top);
                    for (var k = 0; k < At.Length; k++)
                    {
                        if (Top(Fields[k]) == top) At[k] = -1;
                    }
                    // A game with no local fields at all fails each [Local] static: said of the first
                    var noLocal = (Kinds[i] & IdentityWeave.InLocal) != 0 && Local < 0;
                    if (noLocal && saidNoLocal) continue;
                    saidNoLocal |= noLocal;
                    host.Say($"Purr: {Type.FullName}.{Fields[i]}, a static, {why}, so plain C# reads {Type.Name}.{top} as the value it was declared with (its other statics are the match's). If the game was built before this script changed, build it again (see the Console if it fails); if this stays, keep what plain C# reads of it in a static of a kind plain C# is shown (numbers, bools, enums, text, vectors, an Entity, a simulated class, lists and structs of those) and report it.", null);
                    continue;
                }
                stored = true;
                local |= (Kinds[i] & IdentityWeave.InLocal) != 0;
                held |= IdentityWeave.HoldsEntries(Kinds[i]);
                others |= (Kinds[i] & IdentityWeave.Value) == IdentityWeave.AsReference;
            }
            if (!stored) return;
            Filling = 1;
            FillsLocal = local;
            FillsHeld = held;
            FillsOthers = others;
        }

    }

    /// <summary>Registers the static fields of simulated classes. Called by generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class IdentityStatic
    {
        internal static readonly Dictionary<Type, IdentityStatics> Of = new Dictionary<Type, IdentityStatics>();
        internal static readonly List<IdentityStatics> All = new List<IdentityStatics>();
        internal static readonly HashSet<(Type, string)> ReadElsewhere = new HashSet<(Type, string)>();

        /// <summary>Registers a simulated class's static fields and the singleton that holds them.</summary>
        public static void Class(Type owner, string singleton, string[] fields, int[] sizes, int[] kinds, int read, IdentityFillStatics fill)
        {
            if (Of.ContainsKey(owner)) return; // Said again, where Play starts with the last one's statics kept
            var said = new IdentityStatics { Type = owner, Component = singleton, Fields = fields, Sizes = sizes, Kinds = kinds, Read = read, Stores = fill };
            said.Index = All.Count;
            Of[owner] = said;
            All.Add(said);
            IdentityWeave.Version++;
        }

        /// <summary>Records that plain C# reads a static field of a simulated class from another assembly.</summary>
        public static void Reads(Type owner, string field)
        {
            if (ReadElsewhere.Add((owner, field))) IdentityWeave.Version++;
        }
    }
}
