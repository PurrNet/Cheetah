#if PURR_UNITY_AI
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;
#if PURR_AI_NAVIGATION
using Unity.AI.Navigation;
#endif

#pragma warning disable 618 // Unity's older OffMeshLink, which scenes still have

namespace PurrNet.Cheetah.Unity
{
    // A link's settings, as Unity's NavMeshLink and its older OffMeshLink have them: what the one hasn't stays as it starts
    struct PurrLinkIs : IEquatable<PurrLinkIs>
    {
        internal bool enabled, activated, bothWays, follows;
        internal Vector3 start, end;
        internal Transform startOf, endOf;
        internal float width, cost; // (below 0 it's the area's)
        internal int area, agent;

        public bool Equals(PurrLinkIs to) => enabled == to.enabled && activated == to.activated && bothWays == to.bothWays && follows == to.follows
            && start.Equals(to.start) && end.Equals(to.end) && ReferenceEquals(startOf, to.startOf) && ReferenceEquals(endOf, to.endOf)
            && width.Equals(to.width) && cost.Equals(to.cost) && area == to.area && agent == to.agent;

        internal static bool Links(Component one) => one is OffMeshLink
#if PURR_AI_NAVIGATION
            || one is NavMeshLink
#endif
            ;

        internal static PurrLinkIs Of(Behaviour one)
        {
#if PURR_AI_NAVIGATION
            if (one is NavMeshLink link)
            {
                return new PurrLinkIs
                {
                    enabled = link.enabled, bothWays = link.bidirectional, follows = link.autoUpdate, start = link.startPoint, end = link.endPoint,
                    width = link.width, cost = link.costModifier < 0 ? -1 : link.costModifier, area = link.area, agent = link.agentTypeID,
#if PURR_AI_NAVIGATION_2
                    activated = link.activated, startOf = link.startTransform, endOf = link.endTransform,
#else
                    activated = true,
#endif
                };
            }
#endif
            var old = (OffMeshLink)one;
            return new PurrLinkIs
            {
                enabled = old.enabled, activated = old.activated, bothWays = old.biDirectional, follows = old.autoUpdatePositions,
                startOf = old.startTransform, endOf = old.endTransform, cost = old.costOverride < 0 ? -1 : old.costOverride, area = old.area,
            };
        }

        // (Unity joins one to its NavMesh again as most of these are set, so only what's another is)
        internal void Put(Behaviour one)
        {
            var had = Of(one);
#if PURR_AI_NAVIGATION
            if (one is NavMeshLink link)
            {
                if (had.agent != agent) link.agentTypeID = agent;
                if (!had.start.Equals(start)) link.startPoint = start;
                if (!had.end.Equals(end)) link.endPoint = end;
                if (!had.width.Equals(width)) link.width = width;
                if (had.bothWays != bothWays) link.bidirectional = bothWays;
                if (had.area != area) link.area = area;
#if PURR_AI_NAVIGATION_2
                if (!had.cost.Equals(cost)) link.costModifier = cost;
                if (!ReferenceEquals(had.startOf, startOf)) link.startTransform = startOf;
                if (!ReferenceEquals(had.endOf, endOf)) link.endTransform = endOf;
                if (had.activated != activated) link.activated = activated;
#else
                if (!had.cost.Equals(cost)) link.costModifier = (int)cost;
#endif
                // Unity forgets one that follows its object as it goes off, and only then. Said of one that's off already, it's
                // an error each frame once that one is destroyed
                if (had.follows != follows && (!follows || link.gameObject.activeInHierarchy))
                {
                    if (follows) link.enabled = true;
                    link.autoUpdate = follows;
                }
                if (link.enabled != enabled) link.enabled = enabled;
                return;
            }
#endif
            var old = (OffMeshLink)one;
            if (!ReferenceEquals(had.startOf, startOf)) old.startTransform = startOf;
            if (!ReferenceEquals(had.endOf, endOf)) old.endTransform = endOf;
            if (had.bothWays != bothWays) old.biDirectional = bothWays;
            if (had.follows != follows) old.autoUpdatePositions = follows;
            if (had.area != area) old.area = area;
            if (!had.cost.Equals(cost)) old.costOverride = cost;
            if (had.activated != activated) old.activated = activated;
            if (had.enabled != enabled) old.enabled = enabled;
        }

        internal static void Update(Behaviour one)
        {
#if PURR_AI_NAVIGATION
            if (one is NavMeshLink link)
            {
                link.UpdateLink();
                return;
            }
#endif
            ((OffMeshLink)one).UpdatePositions();
        }
    }

    // One of the links on a shown GameObject, which may have any number of them
    internal sealed class PurrLinkShown
    {
        internal static readonly PurrLinkShown[] None = Array.Empty<PurrLinkShown>();

        internal Behaviour Of;
        internal PurrEntity View; // Null once let go
        internal PurrEntityId Entity; // The link of the match's it is: none while that's to be found, or where the match hasn't it
        internal PurrLinkIs Home, Given, Is; // As its file has it, as the match last had it, and as Unity took that
        internal Vector3 Start, End; // Where the match has its ends
        internal uint Seen; // The pass that last found its entity's
        internal float ChangedAt = -1; // When plain code's change of it was first seen
    }

    // The match's links on Unity's own NavMeshLinks (and OffMeshLinks): a View, a HUD and plain C# read from one what the match has
    // of it, and Unity's own agents, which only this machine sees, go over it where the match's do. One that code took from its
    // object is off. Each is as its file has it again once its GameObject is let go. A game that has no link has no
    // Navigation.Link in its schema, and none of this runs.
    //
    // An object's first link is its entity's, and every other is an entity of its own, which no GameObject shows and which names
    // that one (`of`). They're spawned in the Inspector's order.
    public sealed unsafe partial class PurrRunner
    {
        const float LinkSettles = 0.25f; // Seconds: one changed in the Inspector is the match's by then
        const int LinkLooks = 8; // How many are looked at each frame for a change by plain code

        int linkType = -1;
        int linkOf, linkEnabled, linkClosed, linkStart, linkEnd, linkStartOf, linkEndOf, linkWidth, linkBothWays, linkAgent, linkMask, linkArea, linkCost, linkFollows,
            linkOn, linkStartAt, linkEndAt;
        uint linkStamp, linkPass;
        int linkShownAt = -1;
        int linkNext;
        readonly List<PurrLinkShown> links = new List<PurrLinkShown>();
        readonly Dictionary<PurrEntityId, PurrLinkShown> linkShown = new Dictionary<PurrEntityId, PurrLinkShown>();
        readonly List<Behaviour> linksFound = new List<Behaviour>();
        HashSet<string> linksSaid;
        string linkAgentName; // The last agent type asked for by its name, and its number
        int linkAgentNumber;

        void LinkBound()
        {
            linkType = -1;
            linkStamp = 0;
            var type = schema?.TypeIndex("Navigation.Link") ?? -1;
            var t = schema?.Type(type);
            PurrSchemaType Part(string name, out int offset)
            {
                var f = t?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.kind == "struct" ? schema.Type(f.@ref) : null;
            }
            bool At(PurrSchemaType of, int from, string name, string kind, uint size, out int offset)
            {
                var f = of.Field(name);
                offset = f != null ? from + (int)f.offset : 0;
                return f != null && (f.type == kind || f.kind == kind) && f.size == size;
            }
            var info = Part("info", out var its);
            var seen = Part("seen", out var last);
            if (info == null || seen == null) return;
            if (!At(t, 0, "of", "entity", 16, out linkOf) || !At(info, its, "enabled", "bool", 1, out linkEnabled) || !At(info, its, "closed", "bool", 1, out linkClosed)
                || !At(info, its, "start", "float3", 12, out linkStart) || !At(info, its, "end", "float3", 12, out linkEnd)
                || !At(info, its, "startOf", "entity", 16, out linkStartOf) || !At(info, its, "endOf", "entity", 16, out linkEndOf)
                || !At(info, its, "width", "float", 4, out linkWidth) || !At(info, its, "bothWays", "bool", 1, out linkBothWays)
                || !At(info, its, "agent", "text", 8, out linkAgent) || !At(info, its, "mask", "int", 4, out linkMask) || !At(info, its, "area", "int", 4, out linkArea)
                || !At(info, its, "cost", "float", 4, out linkCost) || !At(info, its, "follows", "bool", 1, out linkFollows)
                || !At(seen, last, "on", "bool", 1, out linkOn) || !At(seen, last, "start", "float3", 12, out linkStartAt) || !At(seen, last, "end", "float3", 12, out linkEndAt))
                return;
            linkType = type;
            asked[ownerOf[type]] = true;
        }

        // Once the frame's objects are placed. A frame with the last one's rows and objects (`quiet`) only looks for what plain
        // code changed
        void LinksPlaced(int count, bool quiet)
        {
            if (linkType < 0) return;
            var stamp = packet.Stamp((uint)linkType);
            if (!quiet || stamp == 0 || stamp != linkStamp || linkShownAt != shownSerial)
            {
                var n = packet.Rows((uint)linkType, out var stride, out var entities, out var values);
                if (n > 0 && values == null) return; // (Asked for this frame: the next one's packet has them)
                linkStamp = stamp;
                linkShownAt = shownSerial;
                linkPass++;
                for (var k = 0; k < n; k++)
                {
                    if (entities[k] >= (uint)count) continue;
                    var row = values + (long)k * stride;
                    var entity = packet.Entity((int)entities[k]);
                    if (entity.local) continue;
                    var at = byRow[entities[k]];
                    var on = *(PurrEntityId*)(row + linkOf);
                    if (!on.IsNull) at = ShownAs(on.birth, on.lineage);
                    if (ReferenceEquals(at, null) || at == null) continue;
                    var one = LinkFound(at, entity.Key, row);
                    if (one == null || one.Of == null) continue;
                    one.Seen = linkPass;
                    LinkGiven(one, row);
                }
                for (var i = links.Count - 1; i >= 0; i--)
                {
                    var one = links[i];
                    if (one.View == null || one.Of == null)
                    {
                        // Let go
                        links.RemoveAt(i);
                        if (linkShown.TryGetValue(one.Entity, out var its) && its == one) linkShown.Remove(one.Entity);
                    }
                    else if (!one.Entity.IsNull && one.Seen != linkPass && one.Given.enabled)
                    {
                        var off = one.Given;
                        off.enabled = false;
                        LinkPut(one, off);
                    }
                }
            }
            for (var i = Math.Min(LinkLooks, links.Count); i > 0; i--)
            {
                if (++linkNext >= links.Count) linkNext = 0;
                LinkLooked(links[linkNext]);
            }
        }

        // Which of the object's links the one of the match's is: found once. Of those that no other is, the first in the
        // Inspector that goes the same way, as the build leaves out one that's off where no code turns it on
        PurrLinkShown LinkFound(PurrEntity view, PurrEntityId entity, byte* row)
        {
            if (linkShown.TryGetValue(entity, out var had) && had.View == view) return had;
            if (view.Links == null)
            {
                view.GetComponents(linksFound);
                var count = 0;
                foreach (var one in linksFound) if (PurrLinkIs.Links(one)) count++;
                view.Links = count == 0 ? PurrLinkShown.None : new PurrLinkShown[count];
                count = 0;
                foreach (var one in linksFound)
                {
                    if (!PurrLinkIs.Links(one)) continue;
                    var shown = view.Links[count++] = new PurrLinkShown { Of = one, View = view, Home = PurrLinkIs.Of(one) };
                    shown.Given = shown.Is = shown.Home;
                    links.Add(shown);
                }
                linksFound.Clear();
            }
            PurrLinkShown found = null;
            foreach (var one in view.Links)
            {
                if (!one.Entity.IsNull || one.Of == null) continue;
                if (LinkAs(one, row).Equals(one.Home))
                {
                    found = one;
                    break;
                }
                found ??= one;
            }
            if (found == null) return null;
            found.Entity = entity;
            linkShown[entity] = found;
            return found;
        }

        // What the match has of a link, as its component says it. What that can't say (an end at an object this machine doesn't
        // show, an agent type the project doesn't have) stays as it is
        PurrLinkIs LinkAs(PurrLinkShown shown, byte* row)
        {
            var to = new PurrLinkIs
            {
                enabled = row[linkEnabled] != 0, activated = row[linkClosed] == 0, bothWays = row[linkBothWays] != 0, follows = row[linkFollows] != 0,
                startOf = LinkEnd(*(PurrEntityId*)(row + linkStartOf), shown.Given.startOf), endOf = LinkEnd(*(PurrEntityId*)(row + linkEndOf), shown.Given.endOf),
                cost = *(int*)(row + linkArea) >= 0 ? -1 : *(float*)(row + linkCost), area = shown.Given.area,
            };
            var mask = *(int*)(row + linkMask);
            for (var area = 0; area < 32; area++)
            {
                if ((mask & 1 << area) == 0) continue;
                to.area = area;
                break;
            }
            if (shown.Of is OffMeshLink) return to;
            // (a point that nobody asks stays as it is: an end that's an object's has none)
            to.start = to.startOf != null ? shown.Given.start : *(Vector3*)(row + linkStart);
            to.end = to.endOf != null ? shown.Given.end : *(Vector3*)(row + linkEnd);
            to.width = *(float*)(row + linkWidth);
            to.agent = LinkAgent(packet.Text(*(uint*)(row + linkAgent), linkAgentName), shown.Given.agent);
#if !PURR_AI_NAVIGATION_2
            to.activated = true; // The component of this version of the package has neither
            to.startOf = to.endOf = null;
#endif
            return to;
        }

        Transform LinkEnd(PurrEntityId at, Transform had)
        {
            if (at.IsNull) return null;
            var view = ShownAs(at.birth, at.lineage);
            return view != null ? view.transform : had;
        }

        int LinkAgent(string name, int had)
        {
            if (name == linkAgentName) return linkAgentNumber;
            for (var i = 0; i < NavMesh.GetSettingsCount(); i++)
            {
                var id = NavMesh.GetSettingsByIndex(i).agentTypeID;
                if (name.Length > 0 && NavMesh.GetSettingsNameFromID(id) != name) continue;
                linkAgentName = name;
                return linkAgentNumber = id;
            }
            return had;
        }

        void LinkGiven(PurrLinkShown shown, byte* row)
        {
            var to = LinkAs(shown, row);
            if (!to.Equals(shown.Given)) LinkPut(shown, to);
            if (row[linkOn] == 0) return;
            Vector3 start = *(Vector3*)(row + linkStartAt), end = *(Vector3*)(row + linkEndAt);
            if (start.Equals(shown.Start) && end.Equals(shown.End)) return;
            shown.Start = start;
            shown.End = end;
            // One that follows its object does it by itself in Unity too
            if (!to.follows && to.enabled) PurrLinkIs.Update(shown.Of);
        }

        static void LinkPut(PurrLinkShown shown, in PurrLinkIs to)
        {
            to.Put(shown.Of);
            shown.Given = to;
            shown.Is = PurrLinkIs.Of(shown.Of); // (Unity keeps an area it knows)
            shown.Given.follows = shown.Is.follows; // (One whose object is off follows it from when that's on)
            shown.ChangedAt = -1;
        }

        // One that plain code changed is put back as the match has it, and that's said, once a name
        void LinkLooked(PurrLinkShown shown)
        {
            if (shown.View == null || shown.Of == null || shown.Entity.IsNull) return;
            if (PurrLinkIs.Of(shown.Of).Equals(shown.Is))
            {
                shown.ChangedAt = -1;
                return;
            }
            var now = Time.realtimeSinceStartup;
            if (shown.ChangedAt < 0) shown.ChangedAt = now;
            if (now - shown.ChangedAt < LinkSettles) return;
            LinkPut(shown, shown.Given);
            linksSaid ??= new HashSet<string>();
            if (!linksSaid.Add(shown.Of.name)) return;
            var kind = shown.Of.GetType().Name;
            Debug.LogWarning($"Purr: {shown.Of.name}'s {kind} was changed outside simulated code, so the match changed it back. " +
                $"Change it in a [Simulate], [On<T>] or [Command] method, like `GetComponent<{kind}>().enabled = false;`.", shown.Of);
        }

        // The component that a link of the match's is, and the match's link that a component is: none where it isn't
        internal Component LinkOn(ulong birth, ulong lineage) =>
            linkShown.TryGetValue(new PurrEntityId { birth = birth, lineage = lineage }, out var one) && one.View != null && one.Of != null ? one.Of : null;

        internal PurrEntityId LinkEntity(Component of) => LinkOf(of)?.Entity ?? default;

        internal PurrLinkShown LinkOf(Component of)
        {
            if (of != null && PurrLinkIs.Links(of) && of.TryGetComponent<PurrEntity>(out var view) && view.runner == this && view.Links != null)
            {
                foreach (var one in view.Links)
                    if (ReferenceEquals(one.Of, of)) return one;
            }
            return null;
        }

        // Whether the match has links at all: in a game whose code walks no NavMesh they're Unity's alone
        internal bool HasLinks => linkType >= 0;

        // A GameObject let go has its links as its file does
        static void LinkHome(PurrEntity view)
        {
            var all = view.Links;
            view.Links = null;
            if (all == null) return;
            foreach (var shown in all)
            {
                shown.View = null;
                if (shown.Of != null) shown.Home.Put(shown.Of);
            }
        }
    }
}
#else
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // A project without Unity's AI module has no link to show one on
    public sealed unsafe partial class PurrRunner
    {
        void LinkBound() { }
        void LinksPlaced(int count, bool quiet) { }
        internal Component LinkOn(ulong birth, ulong lineage) => null;
        internal PurrEntityId LinkEntity(Component of) => default;
        static void LinkHome(PurrEntity view) { }
    }
}
#endif
