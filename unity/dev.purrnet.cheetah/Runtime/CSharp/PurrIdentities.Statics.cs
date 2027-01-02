// A simulated class's statics, stored for plain C#. A static the simulation's code uses is the match's, one value in
// a singleton the lowering declares for the class, and plain C# reads the C# static itself (`GameManager.Score` in a
// HUD's Update): each frame, before any Update, the statics plain code reads are stored from the frame's packet by
// the fill the post-processor wrote into their class (Editor/CodeGen/IdentityWeaver.Statics.cs), so the read is this
// frame's value with nothing written for it.
//
// What it costs: nothing for a class none of whose statics plain code reads (its singleton isn't asked of the match,
// and no frame looks at it). For one that is read, a frame compares the singleton's bytes with the ones it last
// stored from, by the machine's own compare, and calls the fill only where they differ: one call a class, each static
// a load and a store, nothing made. A static that is text or a list is stored again where the packet's texts and
// lists are other bytes (Held, as a class's fields), and one that refers to another entity by its class where an
// object anywhere started or stopped showing an entity.
//
// What plain C# then has: the match's value as of the frame's packet, predicted and rolled back with the match. A
// reference names the class on the GameObject that shows the entity, null where none shows it; one to a class its
// entity gained in this very frame (added to an object already awake) is right from the next frame. With no game
// running a static keeps what it last was, as any C# static does until the domain reloads.

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        // What is kept beside a class's statics the frame stores: the singleton's bytes and its local fields' as
        // they were last stored from (-1: nothing kept), the runner's count of which objects show which entities and
        // this file's own as they were, and which texts and lists the packet held (-1 where those weren't looked at)
        sealed class FilledStatics
        {
            internal IdentityStatics Of;
            internal byte[] Seen = Array.Empty<byte>(), SeenLocal = Array.Empty<byte>();
            internal int SeenSize = -1, SeenLocalSize = -1;
            internal int Shown = -1, Listing = -1, Held = -1;
            internal int Fills; // How many times the frame's pass stored them, for the tests to tell a frame that didn't
        }

        static readonly List<FilledStatics> filledStatics = new List<FilledStatics>();

        // Finds each class's statics in the running game (IdentityStatics.Find) and asks the match for the singleton
        // of each one some plain code reads a static of: as a game starts, as another build of it comes in, and as
        // an assembly said more (with the classes: Find)
        static void FindStatics(PurrRunner runner)
        {
            filledStatics.Clear();
            foreach (var statics in IdentityStatic.All)
            {
                statics.Find(host, IdentityStatic.ReadElsewhere);
                if (statics.Filling == 0) continue;
                runner.Want(statics.Component);
                filledStatics.Add(new FilledStatics { Of = statics });
            }
        }

        // Each frame, before the classes' own fills (Pass): the statics plain C# reads, stored where the singleton
        // is another than the one last stored from
        static void FillStatics(PurrRunner runner)
        {
            // (a frame whose packet wasn't read has no singleton to look at)
            if (filledStatics.Count == 0 || runner.packet.Size == 0) return;
            for (var i = 0; i < filledStatics.Count; i++)
            {
                var kept = filledStatics[i];
                var statics = kept.Of;
                // Asked for, and not in the packet in hand: the next one has it
                if (!runner.InPacket(statics.Schema)) continue;
                // Null outside a match, but for the singleton with its result, which is read until the next. The
                // [Local] ones are this machine's, there with no match as with one: what a handler of
                // Disconnected kept of why the last one ended
                var value = runner.packet.Singleton((uint)statics.Schema, out var stride);
                if (value != null && stride != (uint)statics.Size) continue;
                byte* local = null;
                if (statics.FillsLocal)
                {
                    local = runner.packet.Singleton((uint)statics.Local, out var localStride, true);
                    if (local != null && localStride != (uint)statics.LocalSize) local = null;
                }
                if (value == null && local == null) continue;
                var alike = Kept(ref kept.Seen, ref kept.SeenSize, value, value == null ? 0 : statics.Size);
                if (statics.FillsLocal) alike &= Kept(ref kept.SeenLocal, ref kept.SeenLocalSize, local, local == null ? 0 : statics.LocalSize);
                if (statics.FillsOthers)
                {
                    // A reference is answered from which object shows the entity, and from what is on it
                    alike &= kept.Shown == runner.ShownSerial && kept.Listing == listing;
                    kept.Shown = runner.ShownSerial;
                    kept.Listing = listing;
                }
                if (statics.FillsHeld)
                {
                    // Looked at only where the rest says nothing changed: statics stored without are stored once
                    // more, the next frame, with them looked at (as a class's are: Unchanged)
                    if (alike)
                    {
                        var now = runner.TextsSerial();
                        alike = kept.Held == now;
                        kept.Held = now;
                    }
                    else kept.Held = -1;
                }
                if (alike) continue;
                kept.Fills++;
                var around = PurrAround.Open();
                try { statics.Fill((IntPtr)value, (IntPtr)local); }
                finally { around?.Close(); }
            }
        }

        // How many times a frame's pass stored `type`'s statics since they were found in the running game: it stays
        // where a frame finds the singleton as it was. -1 for a class whose statics no frame stores (none is kept,
        // or no plain code reads one). For the tests.
        internal static int StaticFills(Type type)
        {
            for (var i = 0; i < filledStatics.Count; i++)
            {
                if (filledStatics[i].Of.Type == type) return filledStatics[i].Fills;
            }
            return -1;
        }
    }
}
