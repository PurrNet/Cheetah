using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The game's schema (purr_embed_schema): its types as the game's C lays
    // them out, which the view packet's sections and commands go by.
    [Serializable]
    public sealed class PurrSchema
    {
        public uint abi;
        public string hash;   // 16 hex digits: what every view packet of this game says
        // 16 hex digits, of the game's types alone (its structs, enums, events, components and singletons): what the
        // game's C# was written from says the same (PurrTypes.Hash). An object of a scene given another set of
        // components makes another game, and another `hash`, of the same types
        public string typesHash;
        // Which numbers the build gives its prefabs, scenes and their objects (purr_schema_json): the unity.json that says
        // the same is of the same numbers (PurrUnityMap). Empty for a game that numbers none
        [SerializeField] internal string numbers;
        public string game;
        public PurrSchemaType[] types = Array.Empty<PurrSchemaType>();
        public PurrSchemaShape[] shapes = Array.Empty<PurrSchemaShape>(); // What the values are and hold: a field's by its `shape`
        public PurrSchemaEnum[] enums = Array.Empty<PurrSchemaEnum>();
        public int[] components = Array.Empty<int>(); // Match components, by type index
        public int[] singletons = Array.Empty<int>(); // Match singletons, by type index
        public int[] inputs = Array.Empty<int>(); // What a player sends (each IInput), by type index
        public PurrSchemaCommand[] commands = Array.Empty<PurrSchemaCommand>();
        public PurrSchemaWorker[] workers = Array.Empty<PurrSchemaWorker>(); // What another program starts ([Embed] local worker)
        public string[] prefabs = Array.Empty<string>();
        public string[] scenes = Array.Empty<string>();

        [NonSerialized] Dictionary<string, int> byName;
        [NonSerialized] ulong parsedHash, parsedTypesHash;

        public ulong Hash => parsedHash;
        public ulong TypesHash => parsedTypesHash;

        public static PurrSchema Parse(string json)
        {
            var schema = JsonUtility.FromJson<PurrSchema>(json);
            if (schema == null) return null;
            schema.parsedHash = ulong.TryParse(schema.hash, System.Globalization.NumberStyles.HexNumber, null, out var h) ? h : 0;
            schema.parsedTypesHash = ulong.TryParse(schema.typesHash, System.Globalization.NumberStyles.HexNumber, null, out var t) ? t : 0;
            schema.byName = new Dictionary<string, int>();
            schema.placed = new bool[schema.types.Length];
            PurrAround.Wide |= Array.Exists(schema.shapes, PurrCodecs.IsOne);
            // A component's local placement has its component's name, which names the component: the packet's sections,
            // reads and writes go by the component's own type
            for (var i = 0; i < schema.types.Length; i++)
            {
                if (schema.types[i].kind != "placement") schema.byName[schema.types[i].name] = i;
                else if ((uint)schema.types[i].of < (uint)schema.types.Length) schema.placed[schema.types[i].of] = true;
            }
            return schema;
        }

        [NonSerialized] Dictionary<(Type, int), (PurrCodec, string)> given;

        // What writes a value of `cs`, given as an object, as the shape `index`; null, and why where it's known, for one
        // that isn't that. Made once each
        internal PurrCodec Given(Type cs, int index, out string why)
        {
            given ??= new Dictionary<(Type, int), (PurrCodec, string)>();
            if (!given.TryGetValue((cs, index), out var made))
            {
                made.Item2 = PurrCommandValues.Unlike(cs, this, index);
                made.Item1 = made.Item2 == null ? PurrCodecs.Make(cs, this, index) as PurrCodec : null;
                given[(cs, index)] = made;
            }
            why = made.Item2;
            return made.Item1;
        }

        [NonSerialized] bool[] placed;

        // Whether the type `index` is a component this machine's local entities can have (a placement names it)
        public bool Placed(int index)
        {
            return placed != null && (uint)index < (uint)placed.Length && placed[index];
        }

        // A type's index by its Purr name (Combat.Health), or -1.
        public int TypeIndex(string name)
        {
            return name != null && byName != null && byName.TryGetValue(name, out var i) ? i : -1;
        }

        public PurrSchemaType Type(int index)
        {
            return (uint)index < (uint)types.Length ? types[index] : null;
        }

        // What a value is and holds, by a field's `shape` or another shape's `item` or `value`: null for none
        public PurrSchemaShape Shape(int index)
        {
            return (uint)index < (uint)shapes.Length ? shapes[index] : null;
        }

        public int PrefabIndex(string name)
        {
            return Array.IndexOf(prefabs, name);
        }
    }

    [Serializable]
    public sealed class PurrSchemaType
    {
        public string name;
        public string kind;  // "component", "singleton", "struct", "input", "command", "event", "local" or "placement"
        public uint size;
        public int local = -1; // A match component's or singleton's local fields: their type's index, or -1
        public int of = -1;    // A placement's (the component on local entities, in the local world): its component's
        public bool scene;     // A component that's a scene's: the tag of the entities a loaded scene holds
        public string defaults; // A component's value with its declared defaults, its bytes as hex (text and lists empty)
        public PurrSchemaField[] fields = Array.Empty<PurrSchemaField>();

        // `defaults` as bytes: null without them.
        public byte[] DefaultBytes()
        {
            if (string.IsNullOrEmpty(defaults) || defaults.Length != size * 2) return null;
            var bytes = new byte[size];
            for (var i = 0; i < bytes.Length; i++)
            {
                if (!byte.TryParse(defaults.Substring(i * 2, 2), System.Globalization.NumberStyles.HexNumber, null, out bytes[i])) return null;
            }
            return bytes;
        }

        public PurrSchemaField Field(string fieldName)
        {
            foreach (var f in fields)
            {
                if (f.name == fieldName) return f;
            }
            return null;
        }
    }

    // What a value is, however deep it is held: said by purr, so nothing reads it out of a type's name
    [Serializable]
    public sealed class PurrSchemaShape
    {
        public string type; // Its Purr type, to be named by: List<int>
        // "bool", "byte", "char", "int", "long", "float", "double", "quaternion", "color", "rect", "matrix",
        // "doubleMatrix", "enum", "prefab", "struct", "optional", "text", "list", "map", "set", "grid", "array",
        // "entity", "localEntity", "player", "object" or "other"
        public string kind;
        public uint dim;      // Numbers: how many (a matrix's: its columns); a grid's: its axes
        public uint size;     // Its bytes, where it is held
        public uint count;    // An array's: its elements
        public int @ref = -1; // A struct's or an optional's type's index, an enum's or a prefab's enum's
        public int item = -1; // The shape of a list's, an array's, a grid's or an optional's value, a map's or a set's keys
        public int value = -1; // ...and of a map's values
    }

    [Serializable]
    public sealed class PurrSchemaField
    {
        public string name;
        public string type;   // Its Purr type: float3, quaternion, Body, List<int>...
        public string kind;   // "int", "float", "bool", "struct", "enum", "text", "list", "entity" or "plain"
        public uint dim;      // Numbers: how many
        public int @ref = -1; // A struct's or enum's index; a list's of structs, theirs
        public uint offset;
        public uint size;
        public uint element;  // A list's element size
        public int shape = -1; // What it is and holds (PurrSchema.shapes)
        public bool accumulate; // An input's: what each set adds to until a tick takes it ([Accumulate])
        public int kinds = -1; // An int that says what its struct is one of: the enum that names its numbers, by the game's classes
    }

    [Serializable]
    public sealed class PurrSchemaEnum
    {
        public string name;
        public string[] members = Array.Empty<string>();
        public int[] values = Array.Empty<int>();
    }

    // A worker another program starts (purr_embed_work): its place here is its number
    [Serializable]
    public sealed class PurrSchemaWorker
    {
        public string name;
        public int inputs = -1; // Its inputs' type index (its parameters side by side, by their names): -1 for none
        public int result = -1; // Its result's (one field, `value`): -1 for one that returns nothing
    }

    [Serializable]
    public sealed class PurrSchemaCommand
    {
        public string name;
        public int type; // Its value's type index
    }
}
