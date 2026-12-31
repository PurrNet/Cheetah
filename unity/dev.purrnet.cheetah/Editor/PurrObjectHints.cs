using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    /// <summary>How the simulation treats a component.</summary>
    public enum PurrHintWord
    {
        Simulated, // The match has it: what it becomes is said
        Unity,     // The simulation doesn't see it and doesn't need to: it stays as it is on the object the player sees
        NotTaken,  // One would expect it to matter in the match, and it's left out: what is lost and what to do
    }

    /// <summary>Whether an object becomes an entity in the match.</summary>
    public enum PurrHintEntity
    {
        Unknown, // Nothing says: silence
        Yes,
        No,
    }

    /// <summary>One line of the hint, about one component.</summary>
    public sealed class PurrHintRow
    {
        internal Component source; // The actual header, even with repeated kinds or scripts with the same short name
        public string component; // As the Inspector names it: Rigidbody, a script's class
        public PurrHintWord word;
        public string detail;    // After the word, or null

        public static string WordOf(PurrHintWord word) => word == PurrHintWord.Simulated ? "Simulated" : word == PurrHintWord.Unity ? "Unity's" : "Not taken";

        /// <summary>The row as shown: "Rigidbody (Simulated): ..."</summary>
        public string Line => $"{component} ({WordOf(word)})" + (string.IsNullOrEmpty(detail) ? "" : ": " + detail);

        public override string ToString() => Line;
    }

    /// <summary>The hint for one GameObject.</summary>
    public sealed class PurrObjectHint
    {
        public PurrHintEntity entity;
        public bool fromBuild;     // What only the whole game decides is the last build's (Library/Purr/objects.json)
        public string entityLine;  // Whether it is an entity of the match, and why; null where that isn't known
        public bool entityAmber;   // ...and that line says something is lost (an object saved off, left out)
        public List<PurrHintRow> rows = new List<PurrHintRow>();
        public bool shown;         // Whether the simulation has anything to say of the object at all

        /// <summary>Summary of the object's components: "Simulated: Transform, Rigidbody · Unity's: MeshRenderer · 1 not taken".</summary>
        public string summary;

        /// <summary>The tooltip of the mark in the Hierarchy.</summary>
        public string tooltip;

        /// <summary>Whether something on the object isn't supported.</summary>
        public bool notTaken;

        /// <summary>Whether the object has a mark in the Hierarchy.</summary>
        public bool marked;

        // Cached for the Hierarchy and Inspector (PurrObjectHintsGUI).
        internal GUIContent markContent;
        internal Dictionary<Component, PurrHintRow> badges;
        internal int madeAt;

        public override string ToString() => summary + "\n" + (entityLine != null ? entityLine + "\n" : "") + string.Join("\n", rows.Select(r => r.Line));
    }

    // What the simulation takes of an object, for the editor's hint (PurrObjectHintsGUI draws it;
    // unity/dev.purrnet.cheetah/Documentation~/index.md, the same). Every word of it is the bake's, from two answers
    // purr gives:
    //
    // - of a kind of component, by its name: `purr unity --kinds`, asked once for every kind of Unity's components this
    //   editor has (not scripts), in the background, and kept in Library/Purr/hint-kinds.txt by the purr that answered
    //   and the names it was asked, so it is asked again only by another purr or another set of kinds;
    // - of each object of each prefab and scene the last build baked: Library/Purr/objects.json, which the editor's
    //   build writes, read once each time it is written. It is used for an object only where it is surely of that
    //   object: its path names one object (no sibling has its name, nor any object above it one of theirs), and the
    //   kinds the bake read of it are what it has now. Anywhere else the hint says what the types alone say, and
    //   where they don't say (whether an object is an entity, where only the whole game decides), it says nothing.
    //
    // A script is answered here from its class: one deriving from SimulatedIdentity is simulated (its fields are the
    // match's but the [Local] ones), any other is plain C#, which Unity runs. The package's own two, PurrEntity and
    // UnityOnlyPhysics, are answered by purr as the kinds are.
    public static class PurrObjectHints
    {
        internal const string KindsFile = "hint-kinds.txt";
        internal const string RecordFile = "objects.json"; // UNITY_OBJECTS_FILE in compiler/cli/unity_assets.h
        const string Identity = "PurrNet.Cheetah.SimulatedIdentity"; // By name: the editor's assembly is built without the game's API
        const string Local = "PurrNet.Cheetah.LocalAttribute";

        static string Folder => Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr");

        // ---------------------------------------------------------------------------------------------------------
        // What purr says, as it says it

        [Serializable]
        internal sealed class Kind
        {
            public string type, word, becomes, why, setting;
            public bool entity, keeps, read, physics;
        }

        [Serializable]
        sealed class KindsAnswer
        {
            public int version;
            public Kind[] kinds;
        }

        [Serializable]
        internal sealed class Note
        {
            public string component, what, why;
        }

        [Serializable]
        internal sealed class RecordObject
        {
            public string path;
            public bool entity, transform;
            public string[] why;
            public string body, bodyAbove, body2d, body2dAbove;
            public string[] kinds, classes;
            public Note[] notes;
        }

        [Serializable]
        sealed class RecordAsset
        {
            public string guid, path;
            public bool scene;
            public RecordObject[] objects;
        }

        [Serializable]
        sealed class Record
        {
            public int version;
            public RecordAsset[] assets;
        }

        static Dictionary<string, Kind> kinds;                                 // Null until purr has answered
        static Dictionary<string, Dictionary<string, RecordObject>> record;    // By asset GUID, then path; null where there is none
        static long recordWritten = -1;                                        // The record's file's time as it was read
        static string kindsKey;                                                // What the kinds held are the answer to
        static string fetching;                                                // ...the key it is the answer to
        static Task<string> asking;
        static bool waitingForToolchain;

        /// <summary>Serial of what the hints are worked out from: another each time purr's answer or the record changes.</summary>
        internal static int Serial { get; private set; }

        /// <summary>Whether the list of supported components has loaded.</summary>
        public static bool KindsKnown => kinds != null;

        /// <summary>Whether the last build's record of the objects has loaded.</summary>
        public static bool RecordKnown => record != null;

        // ---------------------------------------------------------------------------------------------------------
        // Kinds

        // The names asked of purr: every kind of Unity's components this editor has but scripts, by its class's name
        // (which is how Unity's files key them), and the package's scripts purr reads
        static List<string> Names()
        {
            var names = new SortedSet<string>(StartupKinds.Keys, StringComparer.Ordinal);
            foreach (var type in TypeCache.GetTypesDerivedFrom<Component>())
            {
                if (type.IsGenericType || typeof(MonoBehaviour).IsAssignableFrom(type)) continue;
                names.Add(type.Name);
            }
            return names.ToList();
        }

        // The purr that would answer, by its path and its file's size and time, with the names asked: what an answer
        // kept is the answer to. Null where there's no purr.
        static string KeyOf(string purr, List<string> names)
        {
            var info = new FileInfo(purr);
            return Hash128.Compute($"{purr}|{info.Length}|{info.LastWriteTimeUtc.Ticks}|{string.Join("\n", names)}").ToString();
        }

        // Takes the answer kept in Library/Purr where it's the answer to `key`
        static bool TakeKept(string key)
        {
            try
            {
                var path = Path.Combine(Folder, KindsFile);
                if (!File.Exists(path)) return false;
                var text = File.ReadAllText(path);
                var newline = text.IndexOf('\n');
                if (newline < 0 || text.Substring(0, newline).Trim() != key) return false;
                return Take(text.Substring(newline + 1), key);
            }
            catch (Exception)
            {
                return false; // Unreadable is unasked
            }
        }

        static bool Take(string answer, string key)
        {
            KindsAnswer parsed;
            try
            {
                parsed = JsonUtility.FromJson<KindsAnswer>(answer);
            }
            catch (Exception)
            {
                return false;
            }
            if (parsed == null || parsed.version != 1 || parsed.kinds == null) return false;
            var taken = new Dictionary<string, Kind>(StringComparer.Ordinal);
            foreach (var kind in parsed.kinds)
            {
                if (kind?.type != null) taken[kind.type] = kind;
            }
            kinds = taken;
            kindsKey = key;
            Serial++;
            return true;
        }

        // purr's answer of `names`, or null where it gave none. Off the main thread: it touches nothing of Unity's
        static string Ask(string purr, List<string> names, int waitMilliseconds)
        {
            try
            {
                var start = new ProcessStartInfo
                {
                    FileName = purr,
                    Arguments = "unity --kinds",
                    WorkingDirectory = PurrSettings.ProjectFolder,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardInput = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                };
                using var process = PurrProcesses.Begin(start);
                // purr reads every name before it says anything, so the names are written whole and then its answer read
                process.StandardInput.Write(string.Join("\n", names));
                process.StandardInput.Close();
                var reading = process.StandardOutput.ReadToEndAsync();
                process.StandardError.ReadToEndAsync();
                if (!process.WaitForExit(waitMilliseconds))
                {
                    try
                    {
                        process.Kill();
                    }
                    catch (Exception)
                    {
                    }
                    return null;
                }
                return process.ExitCode == 0 ? reading.Result : null;
            }
            catch (Exception)
            {
                return null; // An answer not had is silence
            }
        }

        // Has purr's answer of the kinds held, or asked for: from what is kept where it's of this purr and these kinds,
        // else from purr, in the background (`wait` 0), or now, for as long as `wait` says
        static void LoadKinds(double wait)
        {
            var purr = PurrSettings.Find(out _);
            waitingForToolchain = purr == null && PurrToolchain.Wanted;
            if (purr == null) return;
            var names = Names();
            var key = KeyOf(purr, names);
            if (asking != null && fetching == key && wait <= 0) return;
            asking = null; // An older request must not overwrite a newer cache hit or synchronous answer.
            if (key == kindsKey) return;
            if (TakeKept(key)) return;
            if (wait > 0)
            {
                var answer = Ask(purr, names, (int)(wait * 1000));
                if (answer != null && Take(answer, key)) Keep(key, answer);
                return;
            }
            fetching = key;
            asking = Task.Run(() => Ask(purr, names, 60000));
        }

        static void Keep(string key, string answer)
        {
            try
            {
                Directory.CreateDirectory(Folder);
                File.WriteAllText(Path.Combine(Folder, KindsFile), key + "\n" + answer);
            }
            catch (Exception)
            {
                // Not kept is asked again by the next editor: nothing to say
            }
        }

        // ---------------------------------------------------------------------------------------------------------
        // The record

        // Reads Library/Purr/objects.json where it was written since it was read. Missing or unreadable is no record,
        // with nothing said: the hint is then the types'
        static void LoadRecord()
        {
            var path = Path.Combine(Folder, RecordFile);
            long written;
            try
            {
                written = File.Exists(path) ? File.GetLastWriteTimeUtc(path).Ticks : 0;
            }
            catch (Exception)
            {
                written = 0;
            }
            if (written == recordWritten) return;
            recordWritten = written;
            var had = record != null;
            record = null;
            if (written != 0)
            {
                try
                {
                    string text;
                    // Shared, as the map is read: purr renames the next over it, which a reader that doesn't share
                    // its deletion would refuse (PurrUnityMap.Read)
                    using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                    using (var reader = new StreamReader(file)) text = reader.ReadToEnd();
                    var parsed = JsonUtility.FromJson<Record>(text);
                    if (parsed != null && parsed.version == 1 && parsed.assets != null)
                    {
                        var read = new Dictionary<string, Dictionary<string, RecordObject>>(StringComparer.Ordinal);
                        foreach (var asset in parsed.assets)
                        {
                            if (string.IsNullOrEmpty(asset?.guid)) continue;
                            var objects = new Dictionary<string, RecordObject>(StringComparer.Ordinal);
                            foreach (var one in asset.objects ?? Array.Empty<RecordObject>())
                            {
                                if (one?.path != null) objects[one.path] = one;
                            }
                            read[asset.guid] = objects;
                        }
                        record = read;
                    }
                }
                catch (Exception)
                {
                    recordWritten = -1; // Met while purr renamed it over, perhaps: read again at the next look
                    record = null;
                }
            }
            if (had || record != null) Serial++;
        }

        /// <summary>
        /// Loads the data for the hints, waiting up to <paramref name="wait"/> seconds. Returns whether the supported
        /// components are known.
        /// </summary>
        public static bool Load(double wait = 0)
        {
            LoadRecord();
            LoadKinds(wait);
            return KindsKnown;
        }

        /// <summary>What a background ask brought, taken on the main thread. Whether anything changed.</summary>
        internal static bool Poll()
        {
            if (asking == null || !asking.IsCompleted) return false;
            var answer = asking.Result;
            asking = null;
            if (answer == null || !Take(answer, fetching)) return false;
            Keep(fetching, answer);
            return true;
        }

        /// <summary>Looks at whether the record was written again (a file's time), and reads it where it was.</summary>
        internal static void Follow()
        {
            LoadRecord();
            // After a package update the executable can arrive without a change to objects.json.
            if (waitingForToolchain && PurrToolchain.Installed) LoadKinds(0);
        }

        // ---------------------------------------------------------------------------------------------------------
        // Where an object is in the record

        static readonly List<Component> components = new List<Component>();

        // The package's own physics components (Runtime/Api, where the project has Unity's physics modules): the
        // simulation's body and joints, each named Purr and Unity's name, which purr reads as the kind of that name,
        // and answers and records by its class's name (purr_twins, compiler/cli/unity_assets.c). Unity's own
        // Rigidbody, Rigidbody2D and joints are Unity's physics', and none of the match's
        static readonly string[] PurrTwins =
        {
            "PurrRigidbody", "PurrWheelCollider", "PurrCharacterController", "PurrHingeJoint", "PurrFixedJoint", "PurrSpringJoint", "PurrCharacterJoint", "PurrConfigurableJoint",
            "PurrRigidbody2D", "PurrHingeJoint2D", "PurrFixedJoint2D", "PurrDistanceJoint2D", "PurrSpringJoint2D",
            "PurrSliderJoint2D", "PurrWheelJoint2D", "PurrFrictionJoint2D",
        };

        // (by their names, as a project may have no AI or Tilemap module)
        const string Agent = "PurrNavMeshAgent", Obstacle = "NavMeshObstacle", Link = "NavMeshLink", OldLink = "OffMeshLink", Tilemap = "Tilemap", Grid = "Grid";

        static bool IsAgent(Component c) => c.GetType() is var type && type.Name == Agent && type.Namespace == "PurrNet.Cheetah";

        // (Unity's own link, which is a script of its AI Navigation package)
        static bool IsLink(Component c) => c.GetType() is var type && type.Name == Link && type.Namespace == "Unity.AI.Navigation";

        // Keep the common marks available during a package download, even with an empty Library. Only the
        // participation flags are needed here. ObjectHintTests compares them with the compiler's --kinds answer.
        internal static readonly Dictionary<string, Kind> StartupKinds = Startup();
        internal static IReadOnlyDictionary<string, Kind> LoadedKinds => kinds;

        static Dictionary<string, Kind> Startup()
        {
            var result = new Dictionary<string, Kind>(StringComparer.Ordinal);
            foreach (var name in new[] { "Transform", "RectTransform", nameof(PurrEntity), Agent, Obstacle, Link, OldLink, Tilemap, Grid })
                result[name] = new Kind { type = name, word = "simulated", read = true };
            foreach (var name in new[] { "Rigidbody", "Rigidbody2D", nameof(UnityOnlyPhysics) })
                result[name] = new Kind { type = name, word = "unity", read = true, keeps = true };
            foreach (var name in PurrTwins.Concat(new[]
            {
                "BoxCollider", "SphereCollider", "CapsuleCollider", "MeshCollider", "TerrainCollider", "CharacterController",
                "BoxCollider2D", "CircleCollider2D", "CapsuleCollider2D", "PolygonCollider2D", "EdgeCollider2D",
                "TilemapCollider2D", "CompositeCollider2D", "PlatformEffector2D"
            })) result[name] = new Kind { type = name, word = "simulated", read = true, physics = true };
            return result;
        }

        // The kind of Unity's one of them is read as (PurrHingeJoint: "HingeJoint"), and null of any other component
        static string TwinKind(Component c)
        {
            if (c == null) return null;
            var type = c.GetType();
            return type.Namespace == "PurrNet.Cheetah" && Array.IndexOf(PurrTwins, type.Name) >= 0 ? type.Name.Substring(4) : null;
        }

        static bool IsPurrBody(Component c) => TwinKind(c) is string kind && (kind == "Rigidbody" || kind == "Rigidbody2D");

        // The kinds the bake reads of an object's components, as the record lists them: Unity's colliders by their
        // kind's name, the package's body and joints by their class's, a Rigidbody of Unity's own (which keeps the
        // object's physics Unity's), PurrEntity, UnityOnlyPhysics. Sorted, so two lists of one object compare as sets
        static List<string> RecordedKinds(GameObject go, Dictionary<string, Kind> kinds)
        {
            var found = new List<string>();
            go.GetComponents(components);
            foreach (var c in components)
            {
                if (c == null) continue;
                var name = c.GetType().Name;
                if (c is PurrEntity) found.Add(name);
                else if (TwinKind(c) != null) found.Add(name);
                else if (c is MonoBehaviour && !(c is UnityOnlyPhysics)) continue;
                else if (kinds.TryGetValue(name, out var kind) && (kind.physics || kind.keeps)) found.Add(name);
            }
            found.Sort(StringComparer.Ordinal);
            return found;
        }

        static bool SameKinds(List<string> now, string[] then)
        {
            var sorted = (then ?? Array.Empty<string>()).ToList();
            sorted.Sort(StringComparer.Ordinal);
            return now.SequenceEqual(sorted);
        }

        // An object's name in a path: '/', '#' and '\' with a '\' before them (game_object_path)
        static void AppendName(StringBuilder path, string name)
        {
            foreach (var c in name)
            {
                if (c == '/' || c == '#' || c == '\\') path.Append('\\');
                path.Append(c);
            }
        }

        // The path of `t` from `root` (exclusive; a prefab's root is ""), or from its scene's roots where `root` is
        // null, as unity.json's nodes have it: null where it would name more than one object, where it or an object
        // above it has a sibling of its name
        static string PathOf(Transform t, Transform root)
        {
            var parts = new List<string>();
            for (var at = t; at != null && at != root; at = at.parent)
            {
                var parent = at.parent;
                var same = 0;
                if (parent != null)
                {
                    for (var i = 0; i < parent.childCount; i++) same += parent.GetChild(i).name == at.name ? 1 : 0;
                }
                else
                {
                    foreach (var top in at.gameObject.scene.GetRootGameObjects()) same += top.name == at.name ? 1 : 0;
                }
                if (same != 1) return null;
                parts.Add(at.name);
            }
            parts.Reverse();
            var path = new StringBuilder();
            foreach (var part in parts)
            {
                if (path.Length > 0) path.Append('/');
                AppendName(path, part);
            }
            return path.ToString();
        }

        // The record of `go` where it is surely of it, or null; `asset` whether the record has its asset at all (an
        // object the bake had nothing to say of is absent from its asset's record)
        static RecordObject Recorded(GameObject go, Dictionary<string, Kind> kinds, out bool known)
        {
            known = false;
            if (record == null) return null;
            string assetPath;
            Transform root;
            var stage = PrefabStageUtility.GetPrefabStage(go);
            if (stage != null)
            {
                assetPath = stage.assetPath;
                root = stage.prefabContentsRoot != null ? stage.prefabContentsRoot.transform : null;
                if (root == null || !go.transform.IsChildOf(root)) return null;
                root = root.parent; // The root's own path is ""
            }
            else if (EditorUtility.IsPersistent(go))
            {
                assetPath = AssetDatabase.GetAssetPath(go);
                root = go.transform.root.parent;
            }
            else
            {
                if (!go.scene.IsValid()) return null;
                assetPath = go.scene.path;
                root = null;
            }
            if (string.IsNullOrEmpty(assetPath)) return null; // A scene never saved: no build has read it
            var guid = AssetDatabase.AssetPathToGUID(assetPath);
            if (string.IsNullOrEmpty(guid) || !record.TryGetValue(guid, out var objects)) return null;
            var path = stage != null || EditorUtility.IsPersistent(go) ? PrefabPath(go.transform, root) : PathOf(go.transform, null);
            if (path == null) return null;
            objects.TryGetValue(path, out var found);
            var now = RecordedKinds(go, kinds);
            // The runner adds a PurrEntity to show an authored object in Play, and it stays as the match ends
            if (Application.IsPlaying(go) && found != null && found.kinds?.Contains(nameof(PurrEntity)) != true) now.Remove(nameof(PurrEntity));
            if (!SameKinds(now, found?.kinds)) return null; // Changed since the build: the types say
            known = true;
            return found;
        }

        // ...of an object of a prefab, from its root (whose path is "")
        static string PrefabPath(Transform t, Transform aboveRoot)
        {
            var parts = new List<string>();
            for (var at = t; at != null && at.parent != aboveRoot; at = at.parent)
            {
                var parent = at.parent;
                if (parent == null) return null;
                var same = 0;
                for (var i = 0; i < parent.childCount; i++) same += parent.GetChild(i).name == at.name ? 1 : 0;
                if (same != 1) return null;
                parts.Add(at.name);
            }
            parts.Reverse();
            var path = new StringBuilder();
            foreach (var part in parts)
            {
                if (path.Length > 0) path.Append('/');
                AppendName(path, part);
            }
            return path.ToString();
        }

        // The warnings the bake said of `go`'s components in the prefab they come from: a warning is said only in the
        // file that has the component, so an instance's are in its prefab's record
        static Note[] FromPrefab(GameObject go, Dictionary<string, Kind> kinds)
        {
            if (record == null || !PrefabUtility.IsPartOfPrefabInstance(go)) return null;
            var source = PrefabUtility.GetCorrespondingObjectFromOriginalSource(go);
            if (source == null || source == go || !EditorUtility.IsPersistent(source)) return null;
            var guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(source));
            if (string.IsNullOrEmpty(guid) || !record.TryGetValue(guid, out var objects)) return null;
            var path = PrefabPath(source.transform, source.transform.root.parent);
            if (path == null || !objects.TryGetValue(path, out var found)) return null;
            return SameKinds(RecordedKinds(source, kinds), found.kinds) ? found.notes : null;
        }

        // ---------------------------------------------------------------------------------------------------------
        // The hint

        static readonly Dictionary<Type, int> identities = new Dictionary<Type, int>(); // 0 plain, 1 simulated, 2 with [Local] fields

        static int IdentityOf(Type type)
        {
            if (identities.TryGetValue(type, out var known)) return known;
            var simulated = false;
            var local = false;
            for (var at = type; at != null && at != typeof(MonoBehaviour); at = at.BaseType)
            {
                if (at.FullName == Identity)
                {
                    simulated = true;
                    break;
                }
                foreach (var field in at.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                {
                    foreach (var attribute in field.GetCustomAttributesData())
                    {
                        if (attribute.AttributeType.FullName == Local) local = true;
                    }
                }
            }
            identities[type] = known = !simulated ? 0 : local ? 2 : 1;
            return known;
        }

        static string Article(string name) => ("AEIOU".IndexOf(char.ToUpperInvariant(name[0])) >= 0 ? "an " : "a ") + name;

        static string ShortName(string name)
        {
            var dot = name.LastIndexOf('.');
            return dot >= 0 ? name.Substring(dot + 1) : name;
        }

        static string LastPart(string path)
        {
            var slash = path.LastIndexOf('/');
            var name = slash >= 0 ? path.Substring(slash + 1) : path;
            return name.Replace("\\", "");
        }

        // The UnityOnlyPhysics on the object or above it, or null
        static UnityOnlyPhysics KeptBy(GameObject go)
        {
            return go.GetComponentInParent<UnityOnlyPhysics>(true);
        }

        // The Rigidbody or Rigidbody2D of Unity's own on the object or above it, or null: Unity's physics has what is
        // on its object and under it, and the match none of it (physics_unity_only, compiler/cli/unity_physics.inc)
        static Component UnitysBody(GameObject go)
        {
#if PURR_UNITY_PHYSICS
            Component body = go.GetComponentInParent<Rigidbody>(true);
            if (body != null) return body;
#endif
#if PURR_UNITY_PHYSICS2D
            // ...but the Rigidbody2D that is there for a CompositeCollider2D alone, which keeps nothing Unity's
            for (var at = go.transform; at != null; at = at.parent)
            {
                if (at.TryGetComponent<Rigidbody2D>(out var flat) && !PurrBodies.HoldsAComposite(flat)) return flat;
            }
#endif
            return null;
        }

        static bool SettingOn(Component c, string setting)
        {
            if (string.IsNullOrEmpty(setting)) return true;
            using var serialized = new SerializedObject(c);
            var property = serialized.FindProperty(setting);
            return property == null || property.propertyType != SerializedPropertyType.Boolean || property.boolValue;
        }

        // Why the record says the object is an entity, in a developer's words
        static List<string> Reasons(RecordObject r)
        {
            var said = new List<string>();
            foreach (var why in r.why ?? Array.Empty<string>())
            {
                switch (why)
                {
                    case "prefab": said.Add("it is a prefab's root"); break;
                    case "PurrEntity": said.Add("its PurrEntity"); break;
                    case "class":
                        var classes = (r.classes ?? Array.Empty<string>()).Select(ShortName).ToList();
                        said.Add(classes.Count == 1 ? $"its simulated class {classes[0]}" : classes.Count > 1 ? $"its simulated classes {string.Join(", ", classes)}" : "its simulated class");
                        break;
                    case "body": said.Add(BodyReason(r.body, r.bodyAbove, "PurrRigidbody")); break;
                    case "body2d": said.Add(BodyReason(r.body2d, r.body2dAbove, "PurrRigidbody2D")); break;
                    case "agent": said.Add("its PurrNavMeshAgent"); break;
                    case "obstacle": said.Add("its NavMeshObstacle"); break;
                    case "link": said.Add("its link from one NavMesh to another"); break;
                    case "tilemap": said.Add("its Tilemap or Grid"); break;
                    case "children": said.Add("the game's code looks at its children"); break;
                    case "named": said.Add("the game's code finds it by name"); break;
                    case "referenced": said.Add("a simulated field is set to it"); break;
                    case "above": said.Add("the game's code can reach it from an object under it"); break;
                }
            }
            return said;
        }

        static string BodyReason(string body, string above, string kind)
        {
            switch (body)
            {
                case "own": return $"its {kind}";
                case "controller": return "its CharacterController";
                case "above": return $"its colliders, on the {kind} of {LastPart(above ?? "")}";
                case "static": return "its static colliders";
                default: return "its physics";
            }
        }

        /// <summary>The hint for <paramref name="go"/>.</summary>
        public static PurrObjectHint Of(GameObject go) => Of(go, kinds ?? StartupKinds);

        internal static PurrObjectHint Of(GameObject go, Dictionary<string, Kind> kinds)
        {
            var hint = new PurrObjectHint();
            if (go == null) return hint;
            var r = Recorded(go, kinds, out var known);
            hint.fromBuild = known;
            var why = r?.why ?? Array.Empty<string>();
            var off = known && why.Contains("off");
            var keptBy = KeptBy(go);
            var unitys = UnitysBody(go);
            go.GetComponents(components);
            var present = components.Where(c => c != null).ToList();

            // Whether it is an entity: the build's word where it has one, else what the types say surely
            bool placed; // The match places the object (its Transform is the match's)
            if (known)
            {
                hint.entity = r != null && r.entity ? PurrHintEntity.Yes : PurrHintEntity.No;
                placed = r != null && r.entity && r.transform;
                if (off)
                {
                    hint.entityLine = "Not in the match: the object is saved off, no game code turns objects on and no simulated field is set to it. Turn it on, or remove it";
                    hint.entityAmber = true;
                }
                else if (hint.entity == PurrHintEntity.Yes)
                {
                    hint.entityLine = "An entity of the match: " + string.Join(", ", Reasons(r))
                        + (why.Contains("keptOff") ? ". It stays off until the game's code turns it on" : "");
                }
                else hint.entityLine = "Not an entity of the match";
            }
            else
            {
                // A simulated class, a PurrEntity, or physics the simulation takes makes an entity whatever else holds,
                // and a body, a class or a PurrEntity one the match places
                var reasons = new List<string>();
                placed = false;
                var colliders = false;
                foreach (var c in present)
                {
                    if (c is PurrEntity || IsAgent(c))
                    {
                        reasons.Add("its " + c.GetType().Name);
                        placed = true;
                    }
                    else if (c is MonoBehaviour && !(c is UnityOnlyPhysics) && TwinKind(c) == null)
                    {
                        if (IdentityOf(c.GetType()) == 0) continue;
                        reasons.Add($"its simulated class {c.GetType().Name}");
                        placed = true;
                    }
                    else if (kinds.TryGetValue(c.GetType().Name, out var kind) && kind.physics && kind.word == "simulated" && keptBy == null && unitys == null)
                    {
                        if (c.GetType().Name == "CharacterController" || IsPurrBody(c)) // (by its name, as a project may have no Physics module)
                        {
                            reasons.Add($"its {c.GetType().Name}");
                            placed = true;
                        }
                        else colliders = true;
                    }
                }
                if (colliders && !placed) reasons.Add("its colliders");
                if (reasons.Count > 0)
                {
                    hint.entity = PurrHintEntity.Yes;
                    hint.entityLine = "An entity of the match once built: " + string.Join(", ", reasons.Distinct());
                }
            }

            // A line a component
            var notes = new List<Note>(r?.notes ?? Array.Empty<Note>());
            var fromPrefab = FromPrefab(go, kinds);
            var said = new HashSet<Note>();
            var read = false;
            foreach (var c in present)
            {
                var type = c.GetType();
                var name = type.Name;
                if (c is PurrComponent generated)
                {
                    hint.rows.Add(new PurrHintRow { source = c, component = name, word = PurrHintWord.Simulated, detail = generated.PurrName });
                    continue;
                }
                if (c is MonoBehaviour && !(c is PurrEntity) && !(c is UnityOnlyPhysics) && !IsAgent(c) && !IsLink(c) && TwinKind(c) == null)
                {
                    var identity = IdentityOf(type);
                    var script = identity == 0
                        ? new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = "plain C#, not part of the match" }
                        : new PurrHintRow { component = name, word = PurrHintWord.Simulated, detail = identity == 2 ? "a simulated class. All its fields except [Local] ones are in the match" : "a simulated class. Its fields are in the match" };
                    script.source = c;
                    hint.rows.Add(script);
                    continue;
                }
                if (!kinds.TryGetValue(name, out var kind)) continue; // Not known: silence
                read |= kind.read && !typeof(Transform).IsAssignableFrom(type);
                // What the bake said of a component of this kind at this object, here and in its prefab
                var mine = notes.Where(n => n.component == name).ToList();
                if (fromPrefab != null) mine.AddRange(fromPrefab.Where(n => n.component == name && !mine.Any(m => m.what == n.what)));
                foreach (var n in mine) said.Add(n);
                // (No code of the match uses a tilemap)
                if ((name == Tilemap || name == Grid) && known && !why.Contains("tilemap")) kind = new Kind { type = name, word = "unity" };
                if (known && (name == Obstacle && !why.Contains("obstacle") || (name == Link || name == OldLink) && !why.Contains("link"))) kind = new Kind { type = name, word = "unity" }; // No code of the match walks a NavMesh, or the build said why it is not in it
                PurrHintRow row = null;
                if (typeof(Transform).IsAssignableFrom(type))
                {
                    if (known || placed)
                    {
                        row = placed && !off
                            ? new PurrHintRow { component = name, word = PurrHintWord.Simulated, detail = kind.becomes }
                            : hint.entity == PurrHintEntity.Yes && !off
                                ? new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = "the match doesn't move this object. It is static scenery" }
                                : new PurrHintRow { component = name, word = PurrHintWord.Unity };
                    }
                }
                else if (kind.physics && keptBy != null)
                {
                    row = new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = $"UnityOnlyPhysics on {(keptBy.gameObject == go ? "this object" : keptBy.name)}" };
                }
                else if (kind.physics && unitys != null)
                {
                    var kept = unitys.GetType().Name;
                    row = new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = $"uses Unity's physics because of the {kept} on {(unitys.gameObject == go ? "this object" : unitys.name)}. Use Purr{kept} for the match" };
                }
                else if (off && (kind.word == "simulated" || kind.word == "left"))
                {
                    row = new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = "the object is off, so it isn't in the match" };
                }
                else if (kind.word == "simulated")
                {
                    // Where the build left this one out at the object (a MeshCollider with no mesh, a sheared box: "...:
                    // it's left out of the simulation"), the build's words alone, not what the kind becomes elsewhere
                    var left = mine.FirstOrDefault(n => n.why != null && n.why.Contains("left out"));
                    row = left != null
                        ? new PurrHintRow { component = name, word = PurrHintWord.NotTaken, detail = $"{left.what}, {left.why}" }
                        : new PurrHintRow { component = name, word = PurrHintWord.Simulated, detail = kind.becomes };
                    if (left != null) mine.Remove(left);
                }
                else if (kind.word == "left")
                {
                    if (!SettingOn(c, kind.setting)) row = new PurrHintRow { component = name, word = PurrHintWord.Unity };
                    else if (kind.entity && hint.entity == PurrHintEntity.No) row = new PurrHintRow { component = name, word = PurrHintWord.Unity };
                    else if (!kind.entity || hint.entity == PurrHintEntity.Yes)
                    {
                        // The build's own words where it said them at the object
                        var note = mine.FirstOrDefault();
                        row = new PurrHintRow { component = name, word = PurrHintWord.NotTaken, detail = note != null ? $"{note.what}, {note.why}" : $"{Article(name)}, {kind.why}" };
                        if (note != null) mine.Remove(note);
                    }
                }
                else if (PurrBodies.HoldsAComposite(c))
                {
                    row = new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = "only here because CompositeCollider2D requires it. The match doesn't use it" };
                }
                else if (kind.word == "unity")
                {
                    row = new PurrHintRow { component = name, word = PurrHintWord.Unity, detail = string.IsNullOrEmpty(kind.becomes) ? null : kind.becomes };
                }
                if (row == null) continue;
                row.source = c;
                hint.rows.Add(row);
                // ...and what else the build said of it there, as a "not taken" of its own
                foreach (var n in mine) hint.rows.Add(new PurrHintRow { source = c, component = name, word = PurrHintWord.NotTaken, detail = $"{n.what}, {n.why}" });
            }
            // What the build said at the object of a component it no longer shows here: said as it was said
            foreach (var n in notes)
            {
                if (!said.Contains(n)) hint.rows.Add(new PurrHintRow { component = n.component, word = PurrHintWord.NotTaken, detail = $"{n.what}, {n.why}" });
            }

            // Shown where the simulation has something to say: an entity, something it takes or leaves out, or physics
            // a UnityOnlyPhysics or a Rigidbody of Unity's own keeps Unity's
            hint.shown = hint.entity == PurrHintEntity.Yes || hint.entityAmber || read && (keptBy != null || unitys != null)
                         || hint.rows.Any(row => row.word != PurrHintWord.Unity);
            if (!hint.shown) return hint;
            hint.notTaken = hint.entityAmber || hint.rows.Any(row => row.word == PurrHintWord.NotTaken);
            hint.marked = hint.entity == PurrHintEntity.Yes || hint.notTaken;
            hint.summary = Summary(hint.rows);
            var tip = new StringBuilder();
            if (hint.entityLine != null) tip.Append(hint.entityLine);
            foreach (var row in hint.rows)
            {
                if (row.word != PurrHintWord.NotTaken) continue;
                if (tip.Length > 0) tip.Append('\n');
                tip.Append(row.Line);
            }
            hint.tooltip = tip.Length > 0 ? tip.ToString() : hint.summary;
            return hint;
        }

        // "Simulated: Transform, Rigidbody · Unity's: MeshRenderer · 1 not taken": each component in its word's list,
        // "×2" where it has two of a kind there, and how many lines are a "not taken"
        static string Summary(List<PurrHintRow> rows)
        {
            string Listed(PurrHintWord word)
            {
                var names = new List<string>();
                var counts = new List<int>();
                foreach (var row in rows)
                {
                    if (row.word != word) continue;
                    var at = names.IndexOf(row.component);
                    if (at >= 0) counts[at]++;
                    else
                    {
                        names.Add(row.component);
                        counts.Add(1);
                    }
                }
                return string.Join(", ", names.Select((name, i) => counts[i] > 1 ? $"{name} ×{counts[i]}" : name));
            }
            var parts = new List<string>();
            var simulated = Listed(PurrHintWord.Simulated);
            if (simulated.Length > 0) parts.Add("Simulated: " + simulated);
            var unitys = Listed(PurrHintWord.Unity);
            if (unitys.Length > 0) parts.Add("Unity's: " + unitys);
            var notTaken = rows.Count(row => row.word == PurrHintWord.NotTaken);
            if (notTaken > 0) parts.Add($"{notTaken} not taken");
            return string.Join(" · ", parts);
        }
    }
}
