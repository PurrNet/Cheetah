// What the runner offers the shown lines of a game's simulated classes (Runtime/CSharp/PurrShown.cs, which knows the
// API those classes are written against and this assembly doesn't): two moments of a frame, and the GameObject of an
// entity the frame's packet no longer has. In a file of its own: the runner's own file has one word (`partial`) and
// two calls of it, both in Show.

using System;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        // Each frame whose packet was read, once the packet's entities have their GameObjects and before the
        // GameObjects of the entities it hasn't are let go: where a line shown once is played on the object of an
        // entity that is gone by the frame that hears it (a death's effect), while the object is still that entity's
        internal static Action<PurrRunner> ViewsLeaving;

        // ...and at the frame's end: its entities placed, their classes' fields stored from the packet, the objects
        // made this frame awake, the frame's events heard. Where the lines kept true are run and every other line
        // shown once is played.
        internal static Action<PurrRunner> ViewsShown;

        // Version of active plain-C# event subscriptions (PurrEvents / SimulatedIdentity.Subscribe): moves when an
        // event type gains its first subscriber or loses its last, so SendReads updates purr_embed_view_want.
        internal static Func<int> ViewsHearingVersion;

        // Marks each schema event type currently subscribed via PurrEvents or SimulatedIdentity.Subscribe in `bits`
        // (SendReads), so zero event data is serialized when no subscriber is registered.
        internal static Action<PurrRunner, ulong[]> ViewsMarkHeard;

        // Whether the game's C# has anything that waits for the server to confirm an event, or had in this Play
        internal static Func<bool> ViewsHearVerified;

        internal int verifiedSaid = -1; // What the match was told of it: 1, 0, or nothing yet

        // Has the match keep what such handlers hear for a machine that falls far behind, where there are any
        void SayVerified()
        {
            var hears = PurrHearing.Verified || (ViewsHearVerified != null && ViewsHearVerified()) ? 1 : 0;
            if (hears != verifiedSaid) library.HearsVerified(embed, (byte)(verifiedSaid = hears));
        }

        internal void MarkRead(ulong[] bits, int type) => Mark(bits, type);

        // The GameObject that shows the match entity of a handle, in the frame's packet or not: one the packet
        // hasn't is still here while ViewsLeaving runs (its Seen is false), and gone after. Null for none.
        internal PurrEntity ViewFor(ulong birth, ulong lineage)
        {
            return shown.TryGetValue(new PurrEntityId { birth = birth, lineage = lineage }, out var view) && !ReferenceEquals(view, null) ? view : null;
        }

        // ...and the one that shows the entity an event of the frame was sent to: at its place among the packet's
        // entities, where the packet has it
        internal PurrEntity ViewFor(in PurrHeard heard)
        {
            var place = heard.TargetPlace;
            var at = place < (uint)shownCount ? byRow[place] : null;
            if (!ReferenceEquals(at, null) && at.entity.birth == heard.TargetBirth && at.entity.lineage == heard.TargetLineage && !at.entity.local) return at;
            return ViewFor(heard.TargetBirth, heard.TargetLineage);
        }

        bool[] later = Array.Empty<bool>(); // By the place of the frame's heard event: it's for later
        uint[] laterPlaces = Array.Empty<uint>();
        int laterCount;

        // Whether the frame's heard event at `at` is for later, as the scene of the entity it's for is still loading: the
        // next frame hears it again (PurrHeard.Again), in its place before what's sent since, until the entity's
        // GameObject is there or the entity is gone. One rule for the lines shown once (PurrShown), the simulated
        // classes' handlers and subscriptions (PurrViews), and a PurrEntity's own listeners (Hear).
        internal bool HearLater(int at, ulong birth, ulong lineage)
        {
            if (!WaitingForScene(birth, lineage)) return false;
            if (later.Length <= at) Array.Resize(ref later, Math.Max(at + 1, later.Length * 2));
            if (later[at]) return true;
            later[at] = true;
            laterCount++;
            return true;
        }

        // Once the frame's are heard: the game keeps those for its next one (purr_embed_hear_again), in the order heard
        void AskLater()
        {
            if (laterPlaces.Length < laterCount) laterPlaces = new uint[Math.Max(laterCount, laterPlaces.Length * 2)];
            var count = 0;
            for (var i = 0; i < later.Length && count < laterCount; i++)
            {
                if (!later[i]) continue;
                later[i] = false;
                laterPlaces[count++] = (uint)i;
            }
            laterCount = 0;
            if (embed == IntPtr.Zero) return;
            fixed (uint* places = laterPlaces) library.HearAgain(embed, places, (uint)count);
        }

        // Whether the match entity of a handle is alive in the frame's packet, has no GameObject yet, and belongs to a
        // Unity scene that is still loading (async LoadScene or waiting for PurrNet's SceneCame)
        bool WaitingForScene(ulong birth, ulong lineage)
        {
            if (waitingSources.Count == 0 || sourceType < 0 || sceneOf.Count >= sceneRoots.Count && placeTaken == 0) return false;
            for (var k = 0; k < waitingSources.Count; k++)
            {
                var row = waitingSources[k];
                if ((uint)row >= (uint)packet.EntityCount) continue;
                var entity = packet.Entity(row);
                if (entity.local || entity.birth != birth || entity.lineage != lineage) continue;
                if (!SourceOf(row, out var asset, out _)) return false;
                var a = map?.Of(asset);
                if (a == null) return false;
                if (!a.scene) return FirstSceneComing(); // A spawned object waits for the match's scene too (MakeView)
                if (SceneOf(row, asset).IsValid()) return false;
                for (var at = row; (uint)at < (uint)packet.EntityCount;)
                {
                    if (SourceOf(at, out var upAsset, out var upNode) && upAsset == asset && upNode == 0)
                        return !scenesClosing.Contains(new SceneRoot(packet.Entity(at)));
                    var cur = packet.Entity(at);
                    if (!cur.hasParent) break;
                    at = (int)cur.parent;
                }
                return true;
            }
            return false;
        }
    }
}
