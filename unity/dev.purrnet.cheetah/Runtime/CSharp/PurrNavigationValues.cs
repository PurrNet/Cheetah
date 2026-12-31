// `Navigation.Link` and `Navigation.OffMeshLinkData` as fields of a simulated class (or in a list of one): C# keeps a link so
// that one that's all zeros is one just made, and the match keeps what it says (UnityLink, which the lowering writes,
// compiler/csharp/Lowering/Lowerer.Unity.Links.cs), and of the other which link it is (the package's LinkCrossing). So each is
// read and written by its members.

#if PURR_UNITY_AI
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.AI;

namespace PurrNet.Cheetah.Unity
{
    static class PurrNavigationValues
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrCodecs.Own[typeof(Navigation.Link)] = (schema, of) => PurrLinkCodec.Of(schema, of);
            PurrCodecs.Own[typeof(Navigation.OffMeshLinkData)] = (schema, of) => PurrLinkDataCodec.Of(of);
        }
    }

    // Where a struct of the match's has what is read of it, by its fields' names
    struct PurrMembers
    {
        internal PurrSchemaType Of;
        internal bool Missing; // One it hasn't, or has as something else

        internal int At(string name, string kind, uint size)
        {
            var f = Of?.Field(name);
            if (f != null && f.size == size && (f.type == kind || f.kind == kind)) return (int)f.offset;
            Missing = true;
            return 0;
        }
    }

    sealed unsafe class PurrLinkCodec : PurrCodec<Navigation.Link>
    {
        int enabled, activated, start, end, startOf, endOf, width, cost, both, follows, area, agent;
        PurrCodec<Transform> reference;
        PurrCodec<string> text;

        internal static PurrLinkCodec Of(PurrSchema schema, PurrSchemaType of)
        {
            var at = new PurrMembers { Of = of };
            var codec = new PurrLinkCodec
            {
                Size = (int)of.size, enabled = at.At("enabled", "bool", 1), activated = at.At("activated", "bool", 1), start = at.At("startPoint", "float3", 12),
                end = at.At("endPoint", "float3", 12), startOf = at.At("startTransform", "entity", 16), endOf = at.At("endTransform", "entity", 16),
                width = at.At("width", "float", 4), cost = at.At("costModifier", "float", 4), both = at.At("bidirectional", "bool", 1),
                follows = at.At("autoUpdate", "bool", 1), area = at.At("area", "int", 4), agent = at.At("agentType", "text", 8),
            };
            if (at.Missing) return null;
            codec.reference = PurrCodecs.Make(typeof(Transform), schema, of.Field("startTransform").shape) as PurrCodec<Transform>;
            codec.text = PurrCodecs.Make(typeof(string), schema, of.Field("agentType").shape) as PurrCodec<string>;
            return codec.reference != null && codec.text != null ? codec : null;
        }

        internal override Navigation.Link Read(byte* at, PurrPacket packet, PurrRunner runner, Navigation.Link had) => at == null ? default : new Navigation.Link
        {
            enabled = at[enabled] != 0, activated = at[activated] != 0, startPoint = *(Vector3*)(at + start), endPoint = *(Vector3*)(at + end),
            startTransform = reference.Read(at + startOf, packet, runner, had.startTransform), endTransform = reference.Read(at + endOf, packet, runner, had.endTransform),
            width = *(float*)(at + width), costModifier = *(float*)(at + cost), bidirectional = at[both] != 0, autoUpdate = at[follows] != 0,
            area = *(int*)(at + area), agentType = text.Read(at + agent, packet, runner, had.agentType),
        };

        internal override void Write(in Navigation.Link value, byte* at, PurrLocalWriter writer, int offset)
        {
            at[enabled] = (byte)(value.enabled ? 1 : 0);
            at[activated] = (byte)(value.activated ? 1 : 0);
            *(Vector3*)(at + start) = value.startPoint;
            *(Vector3*)(at + end) = value.endPoint;
            reference.Write(value.startTransform, at + startOf, writer, -1);
            reference.Write(value.endTransform, at + endOf, writer, -1);
            *(float*)(at + width) = value.width;
            *(float*)(at + cost) = value.costModifier;
            at[both] = (byte)(value.bidirectional ? 1 : 0);
            at[follows] = (byte)(value.autoUpdate ? 1 : 0);
            *(int*)(at + area) = value.area;
            text.Write(value.agentType, at + agent, writer, -1);
        }

        internal override bool Same(in Navigation.Link a, in Navigation.Link b) => a.enabled == b.enabled && a.activated == b.activated && a.startPoint.Equals(b.startPoint)
            && a.endPoint.Equals(b.endPoint) && ReferenceEquals(a.startTransform, b.startTransform) && ReferenceEquals(a.endTransform, b.endTransform) && a.width.Equals(b.width)
            && a.costModifier.Equals(b.costModifier) && a.bidirectional == b.bidirectional && a.autoUpdate == b.autoUpdate && a.area == b.area && a.agentType == b.agentType;
    }

    sealed unsafe class PurrLinkDataCodec : PurrCodec<Navigation.OffMeshLinkData>
    {
        int any, link, index, surface, entry, exit, kind;

        internal static PurrLinkDataCodec Of(PurrSchemaType of)
        {
            var at = new PurrMembers { Of = of };
            var codec = new PurrLinkDataCodec
            {
                Size = (int)of.size, any = at.At("any", "bool", 1), link = at.At("link", "entity", 16), index = at.At("index", "int", 4), surface = at.At("surface", "int", 4),
                entry = at.At("entry", "float3", 12), exit = at.At("exit", "float3", 12), kind = at.At("kind", "int", 4),
            };
            return at.Missing ? null : codec;
        }

        internal override Navigation.OffMeshLinkData Read(byte* at, PurrPacket packet, PurrRunner runner, Navigation.OffMeshLinkData had)
        {
            if (at == null || at[any] == 0) return default;
            var its = *(PurrEntityId*)(at + link);
            var data = new Navigation.OffMeshLinkData
            {
                valid = true, link = new Entity(its.birth, its.lineage), index = *(int*)(at + index), surface = *(int*)(at + surface),
                startPos = *(Vector3*)(at + entry), endPos = *(Vector3*)(at + exit), linkType = (OffMeshLinkType)(*(int*)(at + kind)),
            };
            PurrAgentsShown.Owned(runner, ref data);
            return data;
        }

        internal override void Write(in Navigation.OffMeshLinkData value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.MemClear(at, Size);
            if (!value.valid) return;
            at[any] = 1;
            *(PurrEntityId*)(at + link) = new PurrEntityId { birth = value.link.birth, lineage = value.link.lineage };
            *(int*)(at + index) = value.index;
            *(int*)(at + surface) = value.surface;
            *(Vector3*)(at + entry) = value.startPos;
            *(Vector3*)(at + exit) = value.endPos;
            *(int*)(at + kind) = (int)value.linkType;
        }

        internal override bool Same(in Navigation.OffMeshLinkData a, in Navigation.OffMeshLinkData b) => a.valid == b.valid && a.link == b.link && a.index == b.index
            && a.surface == b.surface && a.startPos.Equals(b.startPos) && a.endPos.Equals(b.endPos) && a.linkType == b.linkType;
    }
}
#endif
