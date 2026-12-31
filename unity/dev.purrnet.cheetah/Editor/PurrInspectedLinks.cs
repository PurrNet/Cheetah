using PurrNet.Cheetah.Unity;
using UnityEngine;
#if PURR_UNITY_AI
using UnityEngine.AI;
#endif

namespace PurrNet.Cheetah.Editor
{
#if PURR_UNITY_AI
    // The fields of Unity's NavMeshLink and OffMeshLink in an Inspector in Play. Each holds what the match has of it already
    // (PurrRunner.Links), so what is another now was changed there, and is written into the match's link as the bake writes it
    // (compiler/cli/unity_links.inc).
    static class PurrInspectedLinks
    {
        internal static bool Is(Component one) => Of(one, out var runner) && !runner.LinkEntity(one).IsNull;

        // One the match hasn't takes no change either, which is said
        internal static bool Takes(Component one) => Of(one, out var runner) && runner.HasLinks;

        static bool Of(Component one, out PurrRunner runner)
        {
            runner = null;
            if (!PurrLinkIs.Links(one) || !one.TryGetComponent<PurrEntity>(out var view) || !view.showing) return false;
            runner = view.runner;
            return runner != null;
        }

        internal static bool Write(Component one, PurrEntity view, out string why)
        {
            var shown = view.runner.LinkOf(one);
            if (shown == null || shown.Entity.IsNull)
            {
                why = "the game was built without this link, as it was off and no simulated code turns a link on. Set it outside Play";
                return false;
            }
            var type = view.runner.schema.TypeIndex("Navigation.Link");
            PurrLinkIs had = shown.Is, now = PurrLinkIs.Of(shown.Of);
            return PurrInspectedEdits.Write(one, view, type, view.runner.schema.Type(type).Field("info"), view.local, v => Put(v, had, now, view.runner), out why, shown.Entity);
        }

        static string Put(PurrValue v, in PurrLinkIs had, in PurrLinkIs now, PurrRunner runner)
        {
            if (now.enabled != had.enabled) Set(v, "enabled", now.enabled ? 1 : 0);
            if (now.activated != had.activated) Set(v, "closed", now.activated ? 0 : 1);
            if (now.bothWays != had.bothWays) Set(v, "bothWays", now.bothWays ? 1 : 0);
            if (now.follows != had.follows) Set(v, "follows", now.follows ? 1 : 0);
            if (!now.start.Equals(had.start)) Set(v, "start", now.start);
            if (!now.end.Equals(had.end)) Set(v, "end", now.end);
            if (!now.width.Equals(had.width))
            {
                Set(v, "width", now.width);
                Set(v, "reach", now.width > 0 ? 0 : -1);
            }
            if (now.area != had.area) Set(v, "mask", 1 << now.area);
            if (now.area != had.area || !now.cost.Equals(had.cost))
            {
                Set(v, "area", now.cost < 0 ? now.area : -1);
                Set(v, "cost", now.cost < 0 ? 1 : now.cost);
            }
            if (now.agent != had.agent)
            {
                var name = NavMesh.GetSettingsNameFromID(now.agent);
                if (string.IsNullOrEmpty(name)) return "the project has no such agent type. Pick one of the Navigation window's";
                Child(v, "agent").text = NavMesh.GetSettingsByIndex(0).agentTypeID == now.agent ? "" : name;
                Set(v, "mask", 1 << now.area); // (none for a type the project hadn't)
            }
            return End(v, "start", now.startOf, had.startOf, now.start, runner) ?? End(v, "end", now.endOf, had.endOf, now.end, runner);
        }

        // An end at another object, or at none again, where it's the point
        static string End(PurrValue v, string end, Transform now, Transform had, Vector3 point, PurrRunner runner)
        {
            if (ReferenceEquals(now, had)) return null;
            var id = now != null ? runner.EntityOf(now.gameObject) : default;
            if (now != null && id.IsNull) return $"{now.name} isn't an object of the match. Drop a scene object that has a blue S in its Inspector";
            if (now != null && PurrInspectedEdits.WithNoPlace(PurrInspection.Now(), id) is string why) return why;
            var bytes = Child(v, end + "Of").bytes;
            System.BitConverter.GetBytes(id.birth).CopyTo(bytes, 0);
            System.BitConverter.GetBytes(id.lineage).CopyTo(bytes, 8);
            if (now == null) Set(v, end, point);
            return null;
        }

        static PurrValue Child(PurrValue v, string name) => v.fields.Find(one => one.field.name == name).value;

        static void Set(PurrValue v, string name, double to) => PurrInspectedBodies.Set(Child(v, name), 0, to);

        static void Set(PurrValue v, string name, Vector3 to)
        {
            for (var i = 0; i < 3; i++) PurrInspectedBodies.Set(Child(v, name), i, to[i]);
        }
    }
#else
    // A project without Unity's AI module has no link
    static class PurrInspectedLinks
    {
        internal static bool Is(Component one) => false;
        internal static bool Takes(Component one) => false;
        internal static bool Write(Component one, PurrEntity view, out string why) => throw new System.NotSupportedException(why = null);
    }
#endif
}
