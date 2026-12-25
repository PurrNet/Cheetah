using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // A component that a simulated class requires beside it, which the file of its prefab or scene hasn't
    public struct PurrMissing
    {
        public string asset; // The prefab's or the scene's path in the project
        public string path;  // The object's, from the prefab's root or the scene's
        public Type needs;   // The component the file lacks
        public Type by;      // The simulated class that requires it

        public override string ToString()
        {
            return $"{asset}: {path} is missing {needs.Name}, required by {by.Name}";
        }
    }

    // Adds what the files of prefabs and scenes lack, as the build refuses them for it. A simulated class requires the
    // components its code takes: the post-processor writes [RequireComponent] on it as Unity compiles, and Unity
    // then adds them with the class. A prefab or a scene saved before the class's code took a component has none
    // in its file. Unity adds it to the objects as it loads the file, in memory alone: the file stays as it was
    // until somebody saves it, and the build, which reads the files, refuses it (the bake's error names the
    // object). So what is missing is found in the files' text, and added by having Unity load and save each file
    // that lacks something: every prefab and scene under Assets, a class added to an object of a nested prefab
    // (a variant's too) in the file that added it. A scene that is open with changes of its owner's is left for
    // its owner to save. PurrBuild calls it and builds again.
    public static class PurrRequirements
    {
        // The base of every simulated class, by name: the editor's assembly is built without the game's API
        const string Identity = "PurrNet.Cheetah.SimulatedIdentity";

        // Said after the bake's error of a missing component, in the Console, where the build adds none itself: in a
        // batch run, which holds the project to the files it has, and while the game plays
        internal const string InBatch = "Open the project in the Unity editor to add it, then commit the prefabs and scenes it saves";
        internal const string InPlay = "The editor adds it when Play ends";

        // Whether a message of the build's is the bake's of a component a simulated class needs and hasn't beside it
        internal static bool Answers(string message) => message.Contains(", which needs ") && message.Contains(" on the same object");

        /// <summary>Finds the required components that are missing in the project's prefabs and scenes.</summary>
        public static List<PurrMissing> Find()
        {
            var found = new List<PurrMissing>();
            var requiring = Requiring();
            if (requiring.Count == 0) return found;
            var scripts = Scripts(requiring);
            foreach (var path in Using(requiring, scripts)) Lacks(path, requiring, scripts, found);
            return found;
        }

        /// <summary>
        /// Adds the missing required components and saves the files. Scenes with unsaved changes are left for you to
        /// save. Returns how many components it added. Does nothing in Play.
        /// </summary>
        public static int Add()
        {
            if (EditorApplication.isPlaying) return 0;
            var requiring = Requiring();
            if (requiring.Count == 0) return 0;
            var scripts = Scripts(requiring);
            var added = 0;
            var saved = 0;
            var lacking = new List<PurrMissing>();
            // In no order: a file saved while a prefab nested in it still lacks is written without what that prefab
            // lacks (Unity keeps it out of the file around the nested one, which the tests hold it to), so no file
            // is given a component that another's repair then makes a second one
            foreach (var path in Using(requiring, scripts))
            {
                lacking.Clear();
                Lacks(path, requiring, scripts, lacking);
                if (lacking.Count == 0) continue;
                if (!(path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase) ? SavePrefab(path, requiring) : SaveScene(path, requiring, ref added))) continue;
                var before = lacking.Count;
                lacking.Clear();
                Lacks(path, requiring, scripts, lacking); // What it lacks still, the build says
                if (lacking.Count == before) continue;
                added += before - lacking.Count;
                saved++;
            }
            if (saved > 0) PurrBuild.Notify($"Added missing components to {saved} prefab{(saved == 1 ? "" : "s")} or scene{(saved == 1 ? "" : "s")}");
            return added;
        }

        // A prefab: its contents loaded apart, which is where Unity adds what a class requires, and saved from there.
        // One open in Prefab Mode with changes that aren't saved is its owner's to save, which writes what it lacks.
        static bool SavePrefab(string path, Dictionary<Type, Type[]> requiring)
        {
            var stage = PrefabStageUtility.GetCurrentPrefabStage();
            if (stage != null && stage.assetPath == path && stage.scene.isDirty) return false;
            var root = PrefabUtility.LoadPrefabContents(path);
            try
            {
                Complete(new[] { root }, requiring, false);
                PrefabUtility.SaveAsPrefabAsset(root, path);
            }
            finally
            {
                PrefabUtility.UnloadPrefabContents(root);
            }
            return true;
        }

        // A scene: saved as it is where it's open, opened beside the others and closed again where it isn't. One that
        // is open with changes that aren't saved is its owner's to save: its objects get what they lack (`added`), which the
        // editor's build reads of them (PurrUnsaved), and its file does as it's saved.
        static bool SaveScene(string path, Dictionary<Type, Type[]> requiring, ref int added)
        {
            var scene = SceneManager.GetSceneByPath(path);
            var open = scene.IsValid() && scene.isLoaded;
            if (open && scene.isDirty)
            {
                added += Complete(scene.GetRootGameObjects(), requiring, true);
                return false;
            }
            if (!open)
            {
                try
                {
                    scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Additive);
                }
                catch (Exception e)
                {
                    Debug.LogWarning($"Purr: {path} couldn't be opened ({e.Message}). Open and save it yourself to add its missing components");
                    return false;
                }
            }
            Complete(scene.GetRootGameObjects(), requiring, false);
            var saved = EditorSceneManager.SaveScene(scene);
            if (!open) EditorSceneManager.CloseScene(scene, true);
            return saved;
        }

        // Adds to the loaded objects what Unity hasn't added itself as it loaded them. A component that came with a
        // prefab nested in another is that prefab's file's to have.
        static int Complete(IEnumerable<GameObject> roots, Dictionary<Type, Type[]> requiring, bool undoable)
        {
            var added = 0;
            foreach (var root in roots)
            {
                foreach (var component in root.GetComponentsInChildren<MonoBehaviour>(true))
                {
                    if (component == null || !requiring.TryGetValue(component.GetType(), out var needs)) continue;
                    if (PrefabUtility.IsPartOfPrefabInstance(component) && !PrefabUtility.IsAddedComponentOverride(component)) continue;
                    foreach (var need in needs)
                    {
                        if (component.GetComponent(need) != null) continue;
                        if (undoable) Undo.AddComponent(component.gameObject, need);
                        else component.gameObject.AddComponent(need);
                        added++;
                    }
                }
            }
            return added;
        }

        // The simulated classes that require components, each with what it requires
        static Dictionary<Type, Type[]> Requiring()
        {
            var requiring = new Dictionary<Type, Type[]>();
            foreach (var type in TypeCache.GetTypesWithAttribute<RequireComponent>())
            {
                if (type.IsAbstract || !Simulated(type)) continue;
                var needs = new List<Type>();
                foreach (RequireComponent require in type.GetCustomAttributes(typeof(RequireComponent), true))
                {
                    Need(needs, require.m_Type0);
                    Need(needs, require.m_Type1);
                    Need(needs, require.m_Type2);
                }
                if (needs.Count > 0) requiring[type] = needs.ToArray();
            }
            return requiring;
        }

        static void Need(List<Type> needs, Type need)
        {
            if (need != null && typeof(Component).IsAssignableFrom(need) && !needs.Contains(need)) needs.Add(need);
        }

        static bool Simulated(Type type)
        {
            for (var above = type.BaseType; above != null; above = above.BaseType)
            {
                if (above.FullName == Identity) return true;
            }
            return false;
        }

        // The script of each class that requires and of each one required, by its GUID, which is how a file names
        // it. A required component that is none of a script's (one of Unity's own) is not looked for in the files:
        // the build checks the simulated classes, which all are scripts.
        static Dictionary<Type, string> Scripts(Dictionary<Type, Type[]> requiring)
        {
            var scripts = new Dictionary<Type, string>();
            foreach (var type in requiring.Keys.Concat(requiring.Values.SelectMany(needs => needs)))
            {
                if (scripts.ContainsKey(type) || !typeof(MonoBehaviour).IsAssignableFrom(type)) continue;
                foreach (var guid in AssetDatabase.FindAssets("t:MonoScript " + type.Name))
                {
                    var script = AssetDatabase.LoadAssetAtPath<MonoScript>(AssetDatabase.GUIDToAssetPath(guid));
                    if (script == null || script.GetClass() != type) continue;
                    scripts[type] = guid;
                    break;
                }
            }
            return scripts;
        }

        // The project's prefabs and scenes that have a class that requires something written in their own file: by
        // the scripts each file uses, which the asset database knows of a file without loading it
        static List<string> Using(Dictionary<Type, Type[]> requiring, Dictionary<Type, string> scripts)
        {
            var theirs = new HashSet<string>();
            foreach (var type in requiring.Keys)
            {
                if (scripts.TryGetValue(type, out var script)) theirs.Add(AssetDatabase.GUIDToAssetPath(script));
            }
            var files = new List<string>();
            foreach (var guid in AssetDatabase.FindAssets("t:Prefab t:Scene", new[] { "Assets" }))
            {
                var path = AssetDatabase.GUIDToAssetPath(guid);
                if (!path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase) && !path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase)) continue;
                if (AssetDatabase.GetDependencies(path, false).Any(theirs.Contains)) files.Add(path);
            }
            files.Sort(StringComparer.Ordinal);
            return files.Distinct().ToList();
        }

        // What the text of the prefab or scene at `path` lacks. Unity's files are documents, each from a line
        // "--- !u!<kind> &<id>" on: a GameObject (kind 1) with its name, a script (114) with its GameObject and its
        // script's GUID, a Transform (4, or 224 for a UI one) with its GameObject and the Transform above it. An
        // object of a prefab nested in the file (a variant's too) is in the file as a document marked "stripped",
        // which says where the object is in that prefab: what that prefab gives it is that prefab's file's, and a
        // class this file adds to it lacks here what neither this file adds beside it nor that prefab has on it.
        static void Lacks(string path, Dictionary<Type, Type[]> requiring, Dictionary<Type, string> scripts, List<PurrMissing> found)
        {
            string[] lines;
            try
            {
                lines = File.ReadAllLines(Path.Combine(PurrSettings.ProjectFolder, path));
            }
            catch (IOException)
            {
                return;
            }
            // A project kept as binary files has no text to read: Unity's own Add Component is what there is
            if (lines.Length == 0 || !lines[0].StartsWith("%YAML", StringComparison.Ordinal)) return;
            var names = new Dictionary<string, string>();          // A GameObject's name, by its id
            var has = new Dictionary<string, List<string>>();      // Its scripts' GUIDs
            var objectOf = new Dictionary<string, string>();       // A Transform's GameObject, by the Transform's id
            var above = new Dictionary<string, string>();          // The Transform above a Transform
            var transformOf = new Dictionary<string, string>();    // A GameObject's Transform
            var sources = new Dictionary<string, string>();        // Where a nested prefab's GameObject is in that prefab, by its id here
            const string marked = " stripped";
            int kind = 0;
            string id = null, on = null;
            bool known = false, whole = false; // The document in hand is read, and is an object of this file's own
            foreach (var line in lines)
            {
                if (line.StartsWith("--- !u!", StringComparison.Ordinal))
                {
                    var amp = line.IndexOf(" &", StringComparison.Ordinal);
                    known = amp > 0 && int.TryParse(line.Substring(7, amp - 7), out kind);
                    whole = known && !line.EndsWith(marked, StringComparison.Ordinal);
                    id = !known ? null : whole ? line.Substring(amp + 2).Trim() : line.Substring(amp + 2, line.Length - amp - 2 - marked.Length).Trim();
                    on = null;
                    continue;
                }
                if (!known) continue;
                if (!whole)
                {
                    if (kind == 1 && line.StartsWith("  m_CorrespondingSourceObject: {fileID: ", StringComparison.Ordinal)) sources[id] = line;
                    continue;
                }
                if (kind == 1)
                {
                    if (line.StartsWith("  m_Name: ", StringComparison.Ordinal)) names[id] = line.Substring(10).Trim();
                    continue;
                }
                if (kind != 114 && kind != 4 && kind != 224) continue;
                if (line.StartsWith("  m_GameObject: {fileID: ", StringComparison.Ordinal))
                {
                    on = Id(line);
                    if (kind == 114) continue;
                    objectOf[id] = on;
                    transformOf[on] = id;
                }
                else if (kind == 114 && on != null && line.StartsWith("  m_Script: {", StringComparison.Ordinal))
                {
                    var at = line.IndexOf("guid: ", StringComparison.Ordinal);
                    if (at < 0) continue;
                    var end = line.IndexOfAny(new[] { ',', '}' }, at);
                    if (!has.TryGetValue(on, out var list)) has[on] = list = new List<string>();
                    list.Add(line.Substring(at + 6, end - at - 6).Trim());
                }
                else if (kind != 114 && line.StartsWith("  m_Father: {fileID: ", StringComparison.Ordinal))
                {
                    above[id] = Id(line);
                }
            }
            foreach (var pair in has)
            {
                var own = names.ContainsKey(pair.Key);
                if (!own && !sources.ContainsKey(pair.Key)) continue;
                foreach (var entry in requiring)
                {
                    if (!scripts.TryGetValue(entry.Key, out var by) || !pair.Value.Contains(by)) continue;
                    foreach (var need in entry.Value)
                    {
                        if (!scripts.TryGetValue(need, out var needed) || pair.Value.Contains(needed)) continue;
                        string at;
                        if (own) at = PathOf(pair.Key, names, transformOf, objectOf, above);
                        else if (FromItsPrefab(sources[pair.Key], need, out at)) continue;
                        found.Add(new PurrMissing { asset = path, path = at, needs = need, by = entry.Key });
                    }
                }
            }
        }

        // Whether an object of a nested prefab has a component from that prefab, the object being where `line` says
        // ("  m_CorrespondingSourceObject: {fileID: 123, guid: ..., type: 3}"). Asked of Unity, which has the prefab
        // with all that is nested in it in turn; `path` is the object's there. True also where it can't be told,
        // so that nothing is said of such an object.
        static bool FromItsPrefab(string line, Type need, out string path)
        {
            path = null;
            var at = line.IndexOf("guid: ", StringComparison.Ordinal);
            if (at < 0 || !long.TryParse(Id(line), out var local)) return true;
            var end = line.IndexOfAny(new[] { ',', '}' }, at);
            if (end < 0) return true;
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(AssetDatabase.GUIDToAssetPath(line.Substring(at + 6, end - at - 6).Trim()));
            if (prefab == null) return true;
            foreach (var transform in prefab.GetComponentsInChildren<Transform>(true))
            {
                if (!AssetDatabase.TryGetGUIDAndLocalFileIdentifier(transform.gameObject, out _, out long its) || its != local) continue;
                path = transform.name;
                for (var up = transform.parent; up != null; up = up.parent) path = up.name + "/" + path;
                return transform.GetComponent(need) != null;
            }
            return true;
        }

        // The id in "  m_Something: {fileID: 123}"
        static string Id(string line)
        {
            var at = line.IndexOf("fileID: ", StringComparison.Ordinal) + 8;
            var end = line.IndexOfAny(new[] { ',', '}' }, at);
            return end > at ? line.Substring(at, end - at).Trim() : "";
        }

        static string PathOf(string item, Dictionary<string, string> names, Dictionary<string, string> transformOf,
            Dictionary<string, string> objectOf, Dictionary<string, string> above)
        {
            var path = names[item];
            // Up by the Transforms: a file's links are its own, and a bound keeps a broken file's loop from one here
            for (var steps = 0; steps < 4096; steps++)
            {
                if (!transformOf.TryGetValue(item, out var transform) || !above.TryGetValue(transform, out var up)) break;
                if (!objectOf.TryGetValue(up, out item) || !names.TryGetValue(item, out var named)) break;
                path = named + "/" + path;
            }
            return path;
        }
    }
}
