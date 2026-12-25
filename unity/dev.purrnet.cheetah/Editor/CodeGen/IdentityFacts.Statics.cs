// What the lowering wrote of a simulated class's statics (`"statics"` in <assembly>.identities.json): the singleton
// that keeps them for the match, and each kept static as a field is said. Read of this assembly's classes and of the
// others', whose statics this assembly's plain code may read.

using System.Collections.Generic;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityFacts
    {
        public sealed partial class Identity
        {
            public string StaticsOf; // The singleton's name in the schema: null for a class with no static kept
            // The statics the simulation keeps that plain C# is to be shown: Name in the singleton, Key the C# field's
            // own name, Kind "state" or "local". Not the ones plain C# keeps for itself (`Instance = this;` in an
            // `Awake` Unity runs: `"plain": true`), which stay as its own code set them.
            public readonly List<Field> Statics = new List<Field>();
        }

        // A class's facts by its metadata name, this assembly's or another's: null for one nothing says
        public Identity Of(string metadata)
        {
            return ByClass.TryGetValue(metadata, out var identity) || Elsewhere.TryGetValue(metadata, out identity) ? identity : null;
        }

        void AddStatics(Identity identity, Dictionary<string, object> said)
        {
            if (!said.TryGetValue("statics", out var value) || !(value is Dictionary<string, object> statics)) return;
            identity.StaticsOf = Text(statics, "singleton");
            if (identity.StaticsOf == null) return;
            foreach (var f in List(statics, "fields"))
            {
                if (!(f is Dictionary<string, object> field)) continue;
                if (field.TryGetValue("plain", out var plain) && plain is bool its && its) continue;
                var kept = new Field { Name = Text(field, "name"), Key = Text(field, "key"), Kind = Text(field, "kind") };
                if (kept.Name != null && kept.Key != null) identity.Statics.Add(kept);
            }
        }
    }
}
