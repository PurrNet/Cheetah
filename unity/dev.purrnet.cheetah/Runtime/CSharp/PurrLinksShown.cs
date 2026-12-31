// The match's links to plain C#: where the ends of the one an agent is on are, and whether others may go into it, as the
// Navigation package has them (packages/navigation/link.purr: EndsAcross, LinkOpen). What Unity's own component has of one is
// read from that, which the runner keeps as the match's is (PurrRunner.Links.cs).

using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    static unsafe class PurrLinksShown
    {
        // Where the running game's Navigation.Link (a component's), Links (code's own) and what says which of a bake's are closed
        // have what is read, found by name once a schema: -1 for what the game hasn't
        static PurrSchema schema;
        static int link, links, off, news, surfaces;
        static int info, seen, allLinks, allSeen, shut, all;
        static uint infoSize, seenSize, shutSize, surfaceSize;
        static int enabled, closed, mask, on, start, end, aside, shutGround, shutIndex, ground;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook() => schema = null;

        static void Lay(PurrSchema now)
        {
            schema = now;
            link = now.TypeIndex("Navigation.Link");
            links = now.TypeIndex("Navigation.Links");
            off = now.TypeIndex("Navigation.Off");
            news = now.TypeIndex("Navigation.LinkNews");
            surfaces = now.TypeIndex("Navigation.Surfaces");
            PurrSchemaType its = null, last = null;
            info = At(now.Type(link), "info", "struct", out var one) ? one : -1;
            seen = At(now.Type(link), "seen", "struct", out one) ? one : -1;
            if (info < 0 || seen < 0) link = -1;
            else
            {
                its = now.Type(now.Type(link).Field("info").@ref);
                last = now.Type(now.Type(link).Field("seen").@ref);
            }
            if (!ListOf(now, links, "all", out allLinks, out infoSize, out var given) || !ListOf(now, links, "seen", out allSeen, out seenSize, out var lasts)) links = -1;
            else
            {
                its ??= given;
                last ??= lasts;
            }
            if (its == null || last == null || !At(its, "enabled", "bool", out enabled) || !At(its, "closed", "bool", out closed) || !At(its, "mask", "int", out mask)
                || !At(last, "on", "bool", out on) || !At(last, "start", "float3", out start) || !At(last, "end", "float3", out end) || !At(last, "aside", "float3", out aside))
                link = links = -1;
            if (!ListOf(now, news, "shut", out shut, out shutSize, out var closes) || !At(closes, "ground", "int", out shutGround) || !At(closes, "index", "int", out shutIndex)
                || !ListOf(now, surfaces, "all", out all, out surfaceSize, out var surface) || !At(surface, "cuts", "struct", out ground)
                || !At(now.Type(surface.Field("cuts").@ref), "id", "int", out var id))
                news = -1;
            else ground += id;
        }

        static bool At(PurrSchemaType of, string name, string kind, out int offset)
        {
            var f = of?.Field(name);
            offset = f != null ? (int)f.offset : 0;
            return f != null && (f.type == kind || f.kind == kind);
        }

        static bool ListOf(PurrSchema now, int type, string name, out int offset, out uint size, out PurrSchemaType of)
        {
            var f = now.Type(type)?.Field(name);
            offset = f != null ? (int)f.offset : 0;
            size = f != null ? f.element : 0;
            of = f != null && f.kind == "list" ? now.Type(f.@ref) : null;
            return of != null;
        }

        static bool Laid(PurrRunner runner)
        {
            var now = runner.schema;
            if (now == null) return false;
            if (now != schema) Lay(now);
            return true;
        }

        static byte* RowOf(PurrRunner runner, int type, int place)
        {
            var row = type < 0 ? -1 : runner.RowOf(type, place);
            return row < 0 ? null : runner.packet.Row((uint)type, row, out _);
        }

        // The ends of a link that's placed on the object `of` (`index` -1), or of one of those code gave it, in the world and
        // `along` its width: false where it isn't there. `open`: whether others may go into it
        internal static bool Ends(PurrRunner runner, PurrEntityId of, int index, float along, out Vector3 from, out Vector3 to, out bool open)
        {
            from = to = default;
            open = false;
            if (!Laid(runner)) return false;
            var place = runner.PlaceOf(of.birth, of.lineage);
            if (place < 0) return false;
            var there = off < 0 || runner.RowOf(off, place) < 0;
            var row = RowOf(runner, index < 0 ? link : links, place);
            if (row == null) return false;
            byte* its = row + info, was = row + seen;
            if (index >= 0)
            {
                its = (byte*)runner.packet.List(*(uint*)(row + allLinks), infoSize, out var count) + index * infoSize;
                was = (byte*)runner.packet.List(*(uint*)(row + allSeen), seenSize, out var seens) + index * seenSize;
                if (index >= count) return false;
                if (index >= seens) was = null;
            }
            open = there && its[enabled] != 0 && its[closed] == 0 && *(int*)(its + mask) != 0;
            if (was == null || was[on] == 0) return false;
            var side = *(Vector3*)(was + aside) * along;
            from = *(Vector3*)(was + start) + side;
            to = *(Vector3*)(was + end) + side;
            return true;
        }

        // Whether others may go into a link: one that a bake made by whose surface it's in
        internal static bool Open(PurrRunner runner, PurrEntityId of, int index, int surface)
        {
            if (surface < 0)
            {
                Ends(runner, of, index, 0, out _, out _, out var open);
                return open;
            }
            if (!Laid(runner)) return false;
            var place = runner.PlaceOf(of.birth, of.lineage);
            if (place < 0 || off >= 0 && runner.RowOf(off, place) >= 0) return false;
            // (most often none is closed, and then the grounds needn't be asked)
            if (news < 0 || Shut(runner, out var count) == null || count == 0) return true;
            var row = RowOf(runner, surfaces, place);
            if (row == null) return false;
            var grounds = (byte*)runner.packet.List(*(uint*)(row + all), surfaceSize, out var many);
            if (surface >= many) return false;
            var id = *(int*)(grounds + surface * surfaceSize + ground);
            var shuts = Shut(runner, out count); // (once more: asking for the grounds may have written the packet again)
            for (var i = 0; i < count; i++)
            {
                var one = shuts + i * shutSize;
                if (*(int*)(one + shutGround) == id && *(int*)(one + shutIndex) == index) return false;
            }
            return true;
        }

        static byte* Shut(PurrRunner runner, out int count)
        {
            count = 0;
            var row = runner.SingletonOf(news);
            return row == null ? null : (byte*)runner.packet.List(*(uint*)(row + shut), shutSize, out count);
        }
    }
}
