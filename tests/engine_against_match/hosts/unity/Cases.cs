// What a file of cases/unity/<2d or 3d>/ extends (Cases3D.cs, Cases2D.cs): it makes scenarios in Make(), each a scene of
// Unity's own objects as the editor would make them, its bodies, joints and animators Unity's, with scripts of its folder's
// scripts/. The same lines make the scene of Unity's own run and the match's, where a scene's bodies become the package's as
// a developer makes them so (its menu's Make Bodies Simulated) before its scripts are put on.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace EngineAgainstMatch
{
    public abstract class Cases
    {
        /// <summary>Ticks a second, and Unity's own fixed steps: its default</summary>
        public const int Rate = 50;

        /// <summary>The layers the project has beside Unity's own: Ghost meets nothing on Default, and Solo nothing on Solo.</summary>
        public const int Ghost = 8, Solo = 9, Enemy = 10;

        protected abstract string Folder { get; } // Before each scenario's name
        protected abstract Allowed[] Allowances { get; }
        protected abstract void Make();

        /// <summary>The project's Default Max Angular Speed and, in 2D, Max Rotation Speed for a case file's scenarios: as a new project has them.</summary>
        protected virtual float TopSpin => 50;
        protected virtual float TopTurn => 360;

        static Action<GameObject> simulate; // Makes an object's bodies, joints and animators the match's. None in Unity's own run
        static Kept kept;
        static Regex[] only;
        static Scenario now;
        static Scene scene;
        static readonly List<(GameObject on, string script, object[] values)> scripts = new List<(GameObject, string, object[])>();
        static readonly List<(GameObject on, string what, string kind, string made)> watches = new List<(GameObject, string, string, string)>();
        static readonly HashSet<GameObject> unitys = new HashSet<GameObject>();
        static readonly List<Action> later = new List<Action>();

        public static void MakeAll(Action<GameObject> asSimulated)
        {
            simulate = asSimulated;
            kept = new Kept();
            only = File.ReadAllLines(Run.Folder + "/only.txt").Select(l => new Regex("^" + Regex.Escape(l).Replace("\\*", ".*") + "$")).ToArray();
            foreach (var folder in new[] { "Scenes", "Made" }) Directory.CreateDirectory("Assets/" + folder);
            AssetDatabase.Refresh();
            Settings();
            foreach (var type in TypeCache.GetTypesDerivedFrom<Cases>().Where(t => !t.IsAbstract && (Run.Game == "all" || Run.Game == t.Name)).OrderBy(t => t.Name, StringComparer.Ordinal))
            {
                var its = (Cases)Activator.CreateInstance(type);
                Physics.defaultMaxAngularSpeed = its.TopSpin; // (a match's build reads them, of its one case file, and Unity's run sets them again before each scene)
                Physics2D.maxRotationSpeed = its.TopTurn;
                its.Make();
                Finish();
            }
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var file in new[] { "DynamicsManager", "Physics2DSettings" }) foreach (var setting in AssetDatabase.LoadAllAssetsAtPath($"ProjectSettings/{file}.asset")) EditorUtility.SetDirty(setting);
            AssetDatabase.SaveAssets();
            kept.Write();
            Run.Say($"{Run.Game}: {kept.scenarios.Count} scenes made");
        }

        // Each frame is a tick, to the bit: from Unity 6 on a captureDeltaTime in seconds gives frames a hair shorter, and what
        // falls on a tick's very edge in an animation then comes one later than in a game
        internal static void FrameATick()
        {
#if UNITY_6000_0_OR_NEWER
            Time.captureDeltaTimeRational = new Unity.IntegerTime.RationalTime(1, new Unity.IntegerTime.RationalTime.TicksPerSecond(Rate, 1));
#else
            Time.captureDeltaTime = Time.fixedDeltaTime;
#endif
        }

        // The project's own settings, in both runs: layers and their matrix. All else is as a new project has it
        static void Settings()
        {
            Time.fixedDeltaTime = 1f / Rate;
            var tags = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/TagManager.asset")[0]);
            foreach (var (layer, name) in new[] { (Ghost, "Ghost"), (Solo, "Solo"), (Enemy, "Enemy") }) tags.FindProperty("layers").GetArrayElementAtIndex(layer).stringValue = name;
            tags.FindProperty("tags").ClearArray();
            tags.FindProperty("tags").InsertArrayElementAtIndex(0);
            tags.FindProperty("tags").GetArrayElementAtIndex(0).stringValue = "Coin";
            tags.ApplyModifiedPropertiesWithoutUndo();
            Physics.IgnoreLayerCollision(0, Ghost);
            Physics.IgnoreLayerCollision(Solo, Solo);
            Physics2D.IgnoreLayerCollision(0, Ghost);
            Physics2D.IgnoreLayerCollision(Solo, Solo);
            foreach (var file in new[] { "TimeManager", "DynamicsManager", "Physics2DSettings", "TagManager" })
            {
                foreach (var setting in AssetDatabase.LoadAllAssetsAtPath($"ProjectSettings/{file}.asset")) EditorUtility.SetDirty(setting);
            }
            AssetDatabase.SaveAssets();
        }

        // ---- A scenario ----

        /// <summary>
        /// Begins a scenario: what's made next is in its scene. `says` is what happens in it, in a sentence. `allow` is what
        /// this one allows of a kind of value where that isn't what its folder's scenarios do.
        /// </summary>
        protected void Scenario(string name, float seconds, string says, params Allowed[] allow)
        {
            Finish();
            scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            now = new Scenario { name = $"{Folder}/{name}", says = says, unit = "m", game = GetType().Name, ticks = Mathf.RoundToInt(seconds * Rate), topSpin = TopSpin, topTurn = TopTurn };
            now.scene = $"Assets/Scenes/{now.name.Replace('/', '_')}.unity";
            now.allow = Allowances.Where(a => allow.All(b => b.kind != a.kind)).Concat(allow).ToList();
        }

        /// <summary>The scenario being made is compared from `seconds` on: what it begins with isn't what it's about.</summary>
        protected static void After(float seconds) => now.from = Mathf.RoundToInt(seconds * Rate) + 1;

        protected static Allowed Place(float within, int ticks = 1) => new Allowed { kind = "place", within = within, ticks = ticks };
        protected static Allowed Turn(float within, int ticks = 1) => new Allowed { kind = "turn", within = within, ticks = ticks };
        protected static Allowed Number(float within, int ticks = 1) => new Allowed { kind = "number", within = within, ticks = ticks };
        protected static Allowed Flag(int ticks) => new Allowed { kind = "flag", ticks = ticks };
        protected static Allowed Count(int ticks) => new Allowed { kind = "count", ticks = ticks };
        protected static Allowed Word(int ticks) => new Allowed { kind = "word", ticks = ticks };

        static void Finish()
        {
            if (now == null) return;
            if (only.Length == 0 || only.Any(o => o.IsMatch(now.name)))
            {
                Complete(scene.GetRootGameObjects());
                foreach (var w in watches) Resolve(w);
                if (!EditorSceneManager.SaveScene(scene, now.scene)) throw new Exception($"{now.name}: its scene can't be saved");
                kept.scenarios.Add(now);
            }
            now = null;
            scripts.Clear();
            watches.Clear();
            unitys.Clear();
            later.Clear();
        }

        // What was made of Unity's own is the match's, and then its scripts and what was left for them
        static void Complete(GameObject[] roots)
        {
            if (simulate != null) foreach (var root in roots) simulate(root);
            var mine = scripts.Where(s => s.on != null && roots.Contains(s.on.transform.root.gameObject)).ToList();
            var on = mine.Select(s => Add(s.on, s.script)).ToList();
            for (var i = 0; i < mine.Count; i++) if (on[i] != null) Give(on[i], mine[i].values);
            foreach (var s in mine) scripts.Remove(s);
            foreach (var act in later) act();
            later.Clear();
        }

        static Component Add(GameObject on, string script)
        {
            if (!now.scripts.Contains(script)) now.scripts.Add(script);
            var type = ScriptType(script);
            if (type == null && simulate == null) throw new Exception($"{now.name}: no script is named {script}");
            return type != null ? on.AddComponent(type) : null; // One the compiler refused: its scenario goes
        }

        static Type ScriptType(string name) => AppDomain.CurrentDomain.GetAssemblies().FirstOrDefault(a => a.GetName().Name == "Assembly-CSharp")?.GetType(name);

        static void Give(UnityEngine.Object on, object[] values)
        {
            for (var i = 0; i < values.Length; i += 2)
            {
                var field = on.GetType().GetField((string)values[i]) ?? throw new Exception($"{now.name}: {on.GetType().Name} has no public field {values[i]}");
                field.SetValue(on, As(values[i + 1], field.FieldType));
            }
            EditorUtility.SetDirty(on);
        }

        // As the Inspector would put it in a field of the type: an object given for its component, a number for another's
        static object As(object value, Type type)
        {
            if (value == null || type.IsInstanceOfType(value)) return value;
            if (value is GameObject go) return type == typeof(Transform) ? go.transform : go.GetComponent(type) ?? throw new Exception($"{now.name}: {go.name} has no {type.Name}");
            if (type == typeof(LayerMask)) return (LayerMask)Convert.ToInt32(value);
            if (type.IsEnum) return value is string s ? Enum.Parse(type, s) : Enum.ToObject(type, value);
            if (type.IsArray || typeof(IList).IsAssignableFrom(type))
            {
                var element = type.IsArray ? type.GetElementType() : type.GetGenericArguments()[0];
                var given = ((IEnumerable)value).Cast<object>().Select(v => As(v, element)).ToArray();
                var array = Array.CreateInstance(element, given.Length);
                given.CopyTo(array, 0);
                return type.IsArray ? array : Activator.CreateInstance(type, array);
            }
            return Convert.ChangeType(value, type);
        }

        // ---- What is made ----

        /// <summary>An object of the scene, `under` another where one is given: `at` and `turned` are of its parent's space.</summary>
        protected static GameObject Thing(string name, Vector3 at = default, Vector3 turned = default, GameObject under = null)
        {
            var made = new GameObject(name);
            if (under != null) made.transform.SetParent(under.transform, false);
            made.transform.localPosition = at;
            made.transform.localEulerAngles = turned;
            return made;
        }

        protected static Vector3 V(float x, float y, float z = 0) => new Vector3(x, y, z);

        /// <summary>Gives an object a script of the folder's scripts/, and its public fields as the Inspector would have them.</summary>
        protected static GameObject Script(GameObject on, string script, params object[] values)
        {
            scripts.Add((on, script, values));
            return on;
        }

        /// <summary>An asset of a ScriptableObject of the folder's scripts/, with its public fields given.</summary>
        protected static ScriptableObject Data(string script, string name, params object[] values)
        {
            if (!now.scripts.Contains(script)) now.scripts.Add(script);
            var type = ScriptType(script);
            if (type == null && simulate == null) throw new Exception($"{now.name}: no script is named {script}");
            if (type == null) return null;
            var made = ScriptableObject.CreateInstance(type);
            Give(made, values);
            return Saved(made, name);
        }

        /// <summary>Its animator stays Unity's own in the match too: one that nobody made simulated.</summary>
        protected static GameObject Unitys(GameObject on)
        {
            unitys.Add(on);
            return on;
        }

        public static bool IsUnitys(GameObject on) => unitys.Contains(on);

        /// <summary>Sets a member of one of Unity's own components by its name, once the scene's are what they'll be.</summary>
        protected static void Set(GameObject on, string component, string member, object value)
        {
            later.Add(() =>
            {
                var its = on.GetComponents<Component>().FirstOrDefault(c => c.GetType().Name == component || c.GetType().Name == "Purr" + component) ?? throw new Exception($"{now.name}: {on.name} has no {component}");
                var property = its.GetType().GetProperty(member) ?? throw new Exception($"{now.name}: {component} has no {member}");
                property.SetValue(its, As(value, property.PropertyType));
                EditorUtility.SetDirty(its);
                PrefabUtility.RecordPrefabInstancePropertyModifications(its);
            });
        }

        /// <summary>A prefab of an object, which goes from the scene.</summary>
        protected static GameObject Prefab(GameObject of)
        {
            var path = Asset(of.name, "prefab");
            Complete(new[] { of });
            var made = PrefabUtility.SaveAsPrefabAsset(of, path);
            UnityEngine.Object.DestroyImmediate(of);
            return made;
        }

        /// <summary>An instance of a prefab in the scene, as one dragged there.</summary>
        protected static GameObject Instance(GameObject prefab, string name, Vector3 at, Vector3 turned = default, GameObject under = null)
        {
            var made = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
            made.name = name;
            if (under != null) made.transform.SetParent(under.transform, false);
            made.transform.localPosition = at;
            made.transform.localEulerAngles = turned;
            return made;
        }

        /// <summary>Saves a mesh, a material or a clip as a file of the project's, and gives it back.</summary>
        protected static T Saved<T>(T asset, string name, string extension = "asset") where T : UnityEngine.Object
        {
            AssetDatabase.CreateAsset(asset, Asset(name, extension));
            return asset;
        }

        protected static string Asset(string name, string extension)
        {
            var path = $"Assets/Made/{now.name.Replace('/', '_')}_{name}.{extension}";
            now.assets.Add(path);
            return path;
        }

        // ---- What is watched ----

        /// <summary>
        /// What the trace has of an object each tick: "place", "turn" and "size" (in the world), "on" (it's active), and the
        /// public fields of its scripts by their names, which are flags, numbers, counts or words by their type. `kind` names
        /// another for a field.
        /// </summary>
        protected static GameObject Watch(GameObject on, string what, string kind = null)
        {
            watches.Add((on, what, kind, null));
            return on;
        }

        /// <summary>...of an object that's made as the match goes, by its name then.</summary>
        protected static void WatchMade(string name, string what) => watches.Add((null, what, null, name));

        static void Resolve((GameObject on, string what, string kind, string made) w)
        {
            var name = w.made ?? w.on.name;
            foreach (var what in w.what.Split(' '))
            {
                var one = new Watched { value = $"{name} {what}", what = what, path = w.made ?? PathOf(w.on.transform), made = w.made != null };
                if (what == "place" || what == "turn" || what == "size") one.kind = what;
                else if (what == "on") one.kind = "flag";
                else
                {
                    var script = w.on.GetComponents<MonoBehaviour>().FirstOrDefault(s => s != null && s.GetType().GetField(what) != null);
                    if (script == null && simulate != null) continue; // Refused, and its scenario with it
                    if (script == null) throw new Exception($"{now.name}: {name} has no {what} to watch");
                    one.script = script.GetType().Name;
                    one.kind = w.kind ?? KindOf(script.GetType().GetField(what).FieldType);
                }
                if (now.watch.Any(o => o.value == one.value)) throw new Exception($"{now.name}: two values are named {one.value}");
                now.watch.Add(one);
            }
        }

        static string KindOf(Type type) => type == typeof(bool) ? "flag" : type == typeof(int) ? "count" : type == typeof(string) ? "word" : "number";

        static string PathOf(Transform of)
        {
            var above = of.parent;
            var beside = above != null ? above.Cast<Transform>() : scene.GetRootGameObjects().Select(o => o.transform);
            if (beside.Count(t => t.name == of.name) > 1) throw new Exception($"{now.name}: two objects are named {of.name}");
            return above != null ? PathOf(above) + "/" + of.name : of.name;
        }
    }
}
