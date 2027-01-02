using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Held = PurrNet.Cheetah.Editor.PurrReplaced.Held;
using Object = UnityEngine.Object;
using Off = PurrNet.Cheetah.Editor.PurrReplaced.Off;
using Swap = PurrNet.Cheetah.Editor.PurrReplaced.Swap;

namespace PurrNet.Cheetah.Editor
{
    // What others changed on a component of a prefab's that the package's took the place of (Make Simulated: PurrBodies,
    // PurrAnimatorMenu and PurrAgentMenu). Unity keeps what a variant, a prefab that holds the prefab, or one placed in a
    // scene changed on it (its overrides) by the component's number in the prefab's file. The new component has another,
    // so each of those would have the prefab's own values again, without a word. As the prefab is saved with it, each
    // change is written for the new component too, in every file that has one:
    // - In a prefab's or a scene's file, in its text, whatever is open: nothing else in the file changes. A scene that is
    //   open, or a prefab open in Prefab Mode, gets them there, and is to be saved as any change to it.
    // - A change of a value alone: what changed nothing follows the prefab as before. A component removed from a variant
    //   stays removed.
    // - The old ones stay where they were, as Unity leaves them. So one Undo of the command brings the old component back
    //   with everybody's changes, and what was written for the new one goes again (Back).
    // What can't be kept is said: a file that can't be read or written, and a joint or a wheel of Unity's that a variant
    // or a scene has of its own on one of the bodies.
    sealed class PurrOverrides : AssetPostprocessor
    {
        /// <summary>
        /// What `made` takes the place of, asked before `old` goes, with the fields it took over by both's names. Null
        /// where no other can have changed it: `old` isn't a prefab's, or was added since the prefab was saved.
        /// </summary>
        internal static Swap Of(Component old, Component made, IReadOnlyList<(string from, string to)> fields, bool idle = false)
        {
            var prefab = AssetDatabase.AssetPathToGUID(PrefabOf(old.gameObject) ?? "");
            var number = string.IsNullOrEmpty(prefab) ? 0 : NumberOf(old);
            if (number == 0) return null;
            return new Swap
            {
                prefab = prefab, old = number, Made = made, unitys = EditorUtility.IsPersistent(old) ? old : null, type = old.GetType().Name, idle = idle,
                from = fields.Select(field => field.from).ToArray(), to = fields.Select(field => field.to).ToArray(),
            };
        }

        /// <summary>
        /// The components named go before the result is disposed: what others changed on them is kept as their prefab is
        /// saved, which for a prefab's asset Unity does with each.
        /// </summary>
        internal static Going Replacing(IEnumerable<Swap> swaps)
        {
            var kept = PurrReplaced.instance;
            var added = swaps.Where(swap => swap != null).ToList();
            foreach (var swap in added)
            {
                kept.swaps.RemoveAll(one => one.prefab == swap.prefab && one.old == swap.old);
                kept.swaps.Add(swap);
            }
            // (one that isn't the asset is asked as it's saved: the scenes have the old ones till then)
            Hold(added.Where(swap => EditorUtility.IsPersistent(swap.Made)).ToList());
            going = true;
            return new Going();
        }

        static bool going;

        internal readonly struct Going : IDisposable
        {
            public void Dispose()
            {
                going = false;
                Carry(true);
            }
        }

        // The file of the prefab an object is one of: the asset itself, open in Prefab Mode, or loaded by a script
        // (PrefabUtility.LoadPrefabContents). Null for a scene's object
        static string PrefabOf(GameObject o)
        {
            if (EditorUtility.IsPersistent(o)) return AssetDatabase.GetAssetPath(o);
            var stage = PrefabStageUtility.GetPrefabStage(o);
            if (stage != null) return stage.assetPath;
            return EditorSceneManager.IsPreviewScene(o.scene) && PurrKeptMeshes.IsPrefab(o.scene.path) ? o.scene.path : null;
        }

        // A component's number in its prefab's file: its own, or where the prefab has it of another, what Unity makes of
        // that one's number and the instance's (Inherited). 0 for one no file has yet
        static long NumberOf(Component c)
        {
            if (AssetDatabase.TryGetGUIDAndLocalFileIdentifier(c, out string _, out long number) && number != 0) return number;
            number = PurrKeptMeshes.NumberInFile(c);
            if (number != 0) return number;
            var source = PrefabUtility.GetCorrespondingObjectFromSource(c);
            var instance = PrefabUtility.GetPrefabInstanceHandle(c);
            if (source == null || instance == null || !AssetDatabase.TryGetGUIDAndLocalFileIdentifier(source, out string _, out number)) return 0;
            var its = PurrKeptMeshes.NumberInFile(instance);
            return its == 0 ? 0 : Inherited(number, its);
        }

        static long Inherited(long number, long instance) => (number ^ instance) & long.MaxValue;

        [InitializeOnLoadMethod]
        static void Watch()
        {
            EditorApplication.playModeStateChanged += state =>
            {
                if (state == PlayModeStateChange.EnteredEditMode) Carry(true);
            };
            PrefabUtility.prefabInstanceUpdated += _ => Open(false);
        }

        // What is to be written in the open scenes, once their objects have the new components: Unity gives them after a
        // prefab's import is over, and says so before the save returns
        static readonly List<Pass> waiting = new List<Pass>();

        static void Open(bool read)
        {
            while (waiting.Count > 0 && (read || waiting[0].IsRead))
            {
                var pass = waiting[0];
                waiting.RemoveAt(0);
                pass.Open();
            }
        }

        // Any save of the prefab: Prefab Mode's, a script's, or Unity's own of an asset changed
        static void OnPostprocessAllAssets(string[] imported, string[] deleted, string[] moved, string[] movedFrom)
        {
            var swaps = PurrReplaced.instance.swaps;
            if (swaps.Count == 0) return;
            var saved = false;
            foreach (var path in imported)
            {
                if (!PurrKeptMeshes.IsPrefab(path)) continue;
                var guid = AssetDatabase.AssetPathToGUID(path);
                Dictionary<long, Component> has = null;
                foreach (var swap in swaps)
                {
                    if (swap.prefab != guid) continue;
                    has ??= ComponentsOf(path);
                    var made = swap.Made != null ? NumberOf(swap.Made) : 0;
                    if (made != 0 && has.ContainsKey(made)) swap.saved = made;
                    // Undone: the old one is back. (One taken off by hand later isn't: then its changes stay, as Unity leaves any)
                    else if (made == 0 && has.ContainsKey(swap.old) && !has.ContainsKey(swap.saved)) swap.saved = 0;
                    saved |= swap.saved != swap.now;
                }
            }
            if (saved && !going) Carry(false);
        }

        sealed class Saving : AssetModificationProcessor
        {
            static string[] OnWillSaveAssets(string[] paths)
            {
                if (PurrReplaced.instance.swaps.Count > 0 && !going)
                {
                    var guids = new HashSet<string>(paths.Where(PurrKeptMeshes.IsPrefab).Select(path => AssetDatabase.AssetPathToGUID(path)));
                    Hold(PurrReplaced.instance.swaps.Where(swap => swap.saved == 0 && swap.Made != null && !EditorUtility.IsPersistent(swap.Made) && guids.Contains(swap.prefab)).ToList());
                }
                return paths;
            }
        }

        static Dictionary<long, Component> ComponentsOf(string path)
        {
            var found = new Dictionary<long, Component>();
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(path);
            if (prefab == null) return found;
            foreach (var c in prefab.GetComponentsInChildren<Component>(true))
            {
                if (c != null && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(c, out string _, out long number)) found[number] = c;
            }
            return found;
        }

        // Writes what is due, for each prefab saved. Not in Play, whose scenes aren't their files: as it ends (Watch).
        // `read` once the open scenes' objects have what was saved
        static void Carry(bool read)
        {
            if (EditorApplication.isPlayingOrWillChangePlaymode) return;
            foreach (var prefab in PurrReplaced.instance.swaps.Where(swap => swap.saved != swap.now).Select(swap => swap.prefab).Distinct().ToList())
            {
                var path = AssetDatabase.GUIDToAssetPath(prefab);
                if (string.IsNullOrEmpty(path)) continue; // (deleted since)
                var due = PurrReplaced.instance.swaps.Where(swap => swap.prefab == prefab && swap.saved != swap.now).ToList();
                var back = due.Where(swap => swap.now != 0).ToList();
                if (back.Count > 0) Run(new Pass(path, back, true), read);
                foreach (var swap in due) swap.now = swap.saved;
                var carried = due.Where(swap => swap.now != 0).ToList();
                if (carried.Count > 0) Run(new Pass(path, carried, false), read);
            }
        }

        static void Run(Pass pass, bool read)
        {
            pass.Files();
            waiting.Add(pass);
            Open(read);
            if (waiting.Count > 0) EditorApplication.delayCall += () => Open(true);
        }

        static IEnumerable<Scene> OpenScenes()
        {
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded) yield return scene;
            }
            var stage = PrefabStageUtility.GetCurrentPrefabStage();
            if (stage != null) yield return stage.scene;
        }

        // The instances of prefabs a scene has, without those in another's
        static List<GameObject> Instances(Scene scene) =>
            All(scene).OfType<Transform>().Select(t => t.gameObject).Where(PrefabUtility.IsOutermostPrefabInstanceRoot).ToList();

        // What an instance's change is of, by its number in the instance's prefab: Unity still knows one that is gone
        static bool Target(SerializedProperty target, out string guid, out long number)
        {
#if UNITY_6000_5_OR_NEWER // (an instance ID before)
            return AssetDatabase.TryGetGUIDAndLocalFileIdentifier(target.objectReferenceEntityIdValue, out guid, out number);
#else
#pragma warning disable CS0618 // Unity 6000.3 names the EntityId, which a field's value doesn't have yet
            return AssetDatabase.TryGetGUIDAndLocalFileIdentifier(target.objectReferenceInstanceIDValue, out guid, out number);
#pragma warning restore CS0618
#endif
        }

        // ...but not one destroyed in the prefab's asset itself, which isn't in its file since
        static bool Is(SerializedProperty target, Component gone) => !(gone is null) && Id(target) == Id(gone);

#if UNITY_6000_5_OR_NEWER
        static EntityId Id(SerializedProperty target) => target.objectReferenceEntityIdValue;
        static EntityId Id(Object gone) => gone.GetEntityId();
#else
#pragma warning disable CS0618
        static int Id(SerializedProperty target) => target.objectReferenceInstanceIDValue;
        static int Id(Object gone) => gone.GetInstanceID();
#pragma warning restore CS0618
#endif

        static IEnumerable<Component> All(Scene scene) =>
            scene.GetRootGameObjects().SelectMany(root => root.GetComponentsInChildren<Component>(true)).Where(c => c != null);

        // What the open scenes' objects lose with the components of `swaps`: which joints hold to one of the bodies, and
        // which component was taken off
        static void Hold(List<Swap> swaps)
        {
            if (swaps.Count == 0) return;
            var going = new HashSet<(string, long)>(swaps.Select(swap => (swap.prefab, swap.old)));
            var held = PurrReplaced.instance.held;
            held.RemoveAll(one => one.on == null || one.to == null || swaps.Any(swap => swap.prefab == one.prefab));
            var off = PurrReplaced.instance.off;
            off.RemoveAll(one => one.root == null || swaps.Any(swap => swap.prefab == one.prefab));
            foreach (var scene in OpenScenes())
            {
                foreach (var root in Instances(scene))
                {
                    using var instance = new SerializedObject(PrefabUtility.GetPrefabInstanceHandle(root));
                    var removed = instance.FindProperty("m_Modification.m_RemovedComponents");
                    for (var i = 0; removed != null && i < removed.arraySize; i++)
                    {
                        if (!Target(removed.GetArrayElementAtIndex(i), out var source, out var number)) continue;
                        foreach (var prefab in swaps.Select(swap => swap.prefab).Distinct()) off.Add(new Off { prefab = prefab, source = source, root = root, number = number });
                    }
                }
                foreach (var joint in All(scene))
                {
                    if (!PurrBodies.IsJoint(joint)) continue;
                    var body = PurrBodies.Connected(joint);
                    for (Object at = body; at != null; at = PrefabUtility.GetCorrespondingObjectFromSource(at))
                    {
                        if (!AssetDatabase.TryGetGUIDAndLocalFileIdentifier(at, out string guid, out long number) || !going.Contains((guid, number))) continue;
                        held.Add(new Held
                        {
                            prefab = guid, on = joint.gameObject, to = body.gameObject, joint = joint.GetType().Name, body = body.GetType().Name,
                            index = Array.IndexOf(joint.GetComponents(joint.GetType()), joint),
                        });
                        break;
                    }
                }
            }
        }

        // One of the components as a file has it: the prefab's own by its number, or as an instance of the prefab in the
        // file has it. What changes it, in a file with an instance of this one, names it by `old`
        sealed class Number
        {
            public Swap swap;
            public long old, now;
            public string guid; // Of the prefab the instance is of, and its numbers there; null for the prefab's own
            public long sourceOld, sourceNow, instance;
        }

        // An object of a file's: `--- !u!54 &5899592946031250298 stripped`, and its lines
        sealed class Part
        {
            public string type; // Rigidbody, PrefabInstance...
            public long number;
            public bool stripped; // Another prefab's, named here as something in the file refers to it
            public int at, end;
            public string source; // A PrefabInstance's prefab, by its guid
        }

        // A prefab's or a scene's file, as Unity writes it in text
        sealed class Written
        {
            static readonly Regex heads = new Regex(@"^--- !u!\d+ &(-?\d+)( stripped)?\r?\n(\w+):", RegexOptions.CultureInvariant | RegexOptions.Multiline);
            // (Unity breaks a long line in two: before the type, by a guid)
            static readonly Regex names = new Regex(@"\G\{fileID: (-?\d+)(?:,\s*guid: ([0-9a-f]{32}),\s*type: \d+)?\}", RegexOptions.CultureInvariant);

            public readonly string path, text, line;
            public readonly Dictionary<long, Part> parts = new Dictionary<long, Part>();
            public readonly List<Part> instances = new List<Part>();
            public readonly List<string> changed = new List<string>(); // The components it changed, by name
            readonly List<(int at, int length, string with)> edits = new List<(int, int, string)>();

            public Written(string path, string text)
            {
                this.path = path;
                this.text = text;
                line = text.Contains("\r\n") ? "\r\n" : "\n";
                Part last = null;
                foreach (Match head in heads.Matches(text))
                {
                    if (last != null) last.end = head.Index;
                    last = new Part { type = head.Groups[3].Value, number = long.Parse(head.Groups[1].Value, CultureInfo.InvariantCulture), stripped = head.Groups[2].Success, at = head.Index, end = text.Length };
                    parts[last.number] = last;
                    if (last.type == "PrefabInstance") instances.Add(last);
                }
                foreach (var instance in instances) Names(instance, "m_SourcePrefab", out _, out instance.source);
            }

            // What a field of an object's names: an object of the file's by its number, or with a guid another file's
            public bool Names(Part part, string field, out long number, out string guid)
            {
                number = 0;
                guid = null;
                var name = "\n  " + field + ": ";
                var at = text.IndexOf(name, part.at, part.end - part.at, StringComparison.Ordinal);
                if (at < 0) return false;
                var match = names.Match(text, at + name.Length);
                if (!match.Success) return false;
                number = long.Parse(match.Groups[1].Value, CultureInfo.InvariantCulture);
                guid = match.Groups[2].Success ? match.Groups[2].Value : null;
                return number != 0;
            }

            // The object a field names, in this file
            public Part At(Part part, string field) => part != null && Names(part, field, out var number, out var guid) && guid == null && parts.TryGetValue(number, out var found) ? found : null;

            public string Name(Part part)
            {
                var match = Regex.Match(text.Substring(part.at, part.end - part.at), @"\n  m_Name: ([^\r\n]*)");
                return match.Success ? match.Groups[1].Value : "";
            }

            // The file's own components on one of its objects
            public IEnumerable<Part> On(Part o)
            {
                if (on == null)
                {
                    on = new Dictionary<long, List<Part>>();
                    foreach (var part in parts.Values)
                    {
                        if (part.stripped || !Names(part, "m_GameObject", out var its, out _)) continue;
                        if (!on.TryGetValue(its, out var list)) on[its] = list = new List<Part>();
                        list.Add(part);
                    }
                }
                return on.TryGetValue(o.number, out var found) ? found : Enumerable.Empty<Part>();
            }

            Dictionary<long, List<Part>> on;

            public void Edit(int at, int length, string with) => edits.Add((at, length, with));

            // (a file edited by hand can end in the middle of a line)
            public void Append(string with)
            {
                Edit(text.Length, 0, (appended || text.EndsWith("\n", StringComparison.Ordinal) ? "" : line) + with);
                appended = true;
            }

            bool appended;

            public bool Changed => edits.Count > 0;

            public string Result()
            {
                var result = new StringBuilder(text.Length + 1024);
                var from = 0;
                foreach (var (at, length, with) in edits.OrderBy(edit => edit.at)) // (in order: those at one place stay as they came)
                {
                    result.Append(text, from, at - from).Append(with);
                    from = at + length;
                }
                return result.Append(text, from, text.Length - from).ToString();
            }
        }

        // One prefab's components, and everything that has the prefab in it
        sealed class Pass
        {
            static readonly Regex changes = new Regex(
                @"    - target: \{fileID: (?<number>-?\d+),\s*guid: (?<guid>[0-9a-f]{32}),\s*type: (?<type>\d+)\}\r?\n" +
                @"      propertyPath: (?<path>[^\r\n]*)\r?\n" +
                @"      value:(?<value>[^\r\n]*(?:\r?\n(?!      objectReference: )[^\r\n]*)*)\r?\n" +
                @"      objectReference: (?<object>\{fileID: (?<named>-?\d+)(?<other>,\s*guid: [0-9a-f]{32},\s*type: \d+)?\})\r?\n", RegexOptions.CultureInvariant);
            static readonly Regex removals = new Regex(@"    - \{fileID: (-?\d+),\s*guid: ([0-9a-f]{32}),\s*type: \d+\}\r?\n", RegexOptions.CultureInvariant);

            readonly string prefab; // Its path
            readonly bool back; // Undone: what was written for the new ones goes
            readonly Dictionary<string, List<Number>> numbers = new Dictionary<string, List<Number>>(); // By the file's path
            readonly Dictionary<string, Written> files = new Dictionary<string, Written>();
            readonly Dictionary<string, Dictionary<long, Component>> assets = new Dictionary<string, Dictionary<long, Component>>();
            readonly List<string> kept = new List<string>(), open = new List<string>();

            public Pass(string prefab, List<Swap> swaps, bool back)
            {
                this.prefab = prefab;
                this.back = back;
                numbers[prefab] = swaps.Select(swap => new Number { swap = swap, old = swap.old, now = swap.now }).ToList();
            }

            // The files of the prefabs and scenes that aren't open
            public void Files()
            {
                var users = Users();
                // (a prefab changed in the Inspector and not written yet)
                foreach (var path in users)
                    if (PurrKeptMeshes.IsPrefab(path)) AssetDatabase.SaveAssetIfDirty(new GUID(AssetDatabase.AssetPathToGUID(path)));
                foreach (var path in users) NumbersOf(path);
                var opened = OpenScenes().Select(scene => scene.path).ToList();
                var stage = PrefabStageUtility.GetCurrentPrefabStage();
                var written = new List<string>();
                foreach (var path in users)
                {
                    if (files[path] == null || opened.Contains(path) || (stage != null && stage.assetPath == path)) continue;
                    var file = files[path];
                    foreach (var instance in file.instances) Rewrite(file, instance);
                    if (!back) SayOwn(file);
                    if (file.Changed && Write(file)) written.Add(path);
                }
                if (written.Count > 0)
                {
                    AssetDatabase.StartAssetEditing();
                    try
                    {
                        foreach (var path in written) AssetDatabase.ImportAsset(path);
                    }
                    finally
                    {
                        AssetDatabase.StopAssetEditing();
                    }
                    assets.Clear(); // (made again)
                }
            }

            List<Scene> Opened()
            {
                var opened = OpenScenes().ToList();
                var stage = PrefabStageUtility.GetCurrentPrefabStage();
                if (stage != null && stage.assetPath == prefab) opened.Remove(stage.scene);
                return opened;
            }

            static string SourceOf(GameObject root) => AssetDatabase.GetAssetPath(PrefabUtility.GetCorrespondingObjectFromSource(root)) ?? "";

            // Whether the open scenes' objects have the components as the prefab was saved
            public bool IsRead => Opened().All(scene => Instances(scene).All(root =>
            {
                var source = SourceOf(root);
                if (!numbers.TryGetValue(source, out var its) || its.Count == 0) return true;
                var on = On(root);
                return its.All(one =>
                {
                    if (!(Asset(source, back ? one.old : one.now) is Component c)) return true;
                    if (!on.TryGetValue(c, out var live)) return IsOff(root, source, one) || HasItsOwn(root, c);
                    return !back || !one.swap.idle || live.GetComponent("Purr" + one.swap.type) == null; // (it was there all along)
                });
            }));

            // An instance's components by its prefab's
            static Dictionary<Object, Component> On(GameObject root)
            {
                var on = new Dictionary<Object, Component>();
                foreach (var c in root.GetComponentsInChildren<Component>(true))
                {
                    var its = c == null ? null : PrefabUtility.GetCorrespondingObjectFromSource(c);
                    if (its != null) on[its] = c;
                }
                return on;
            }

            // Whether an instance added one of a prefab's component's type itself, to an object that can have no other: then
            // Unity gives it none
            static bool HasItsOwn(GameObject root, Component c) => IsAlone(c) && root.GetComponentsInChildren(c.GetType(), true).Any(its =>
                PrefabUtility.GetCorrespondingObjectFromSource(its) == null && PrefabUtility.GetCorrespondingObjectFromSource(its.gameObject) == c.gameObject);

            static bool IsOff(GameObject root, string source, Number one) =>
                PurrReplaced.instance.off.Any(off => off.root == root && off.number == one.old && AssetDatabase.GUIDToAssetPath(off.source) == source);

            // The scenes that are open
            public void Open()
            {
                var stage = PrefabStageUtility.GetCurrentPrefabStage();
                foreach (var scene in Opened()) InOpen(scene, stage != null && scene == stage.scene ? stage.assetPath : scene.path);
                if (back || (kept.Count == 0 && open.Count == 0)) return;
                Debug.Log($"Purr: {string.Join(", ", kept.Concat(open))}: what they changed on {prefab}'s components is on the new ones too." +
                          (open.Count > 0 ? $" Save {string.Join(", ", open)}, which {(open.Count == 1 ? "is" : "are")} open." : ""));
            }

            // Every prefab and scene that has the prefab in it, at any depth, each after what it has
            List<string> Users()
            {
                var having = new Dictionary<string, List<string>>();
                foreach (var guid in AssetDatabase.FindAssets("t:Prefab").Concat(AssetDatabase.FindAssets("t:Scene")).Distinct())
                {
                    var path = AssetDatabase.GUIDToAssetPath(guid);
                    if (!PurrKeptMeshes.IsPrefab(path) && !PurrKeptMeshes.IsScene(path)) continue;
                    foreach (var its in AssetDatabase.GetDependencies(path, false))
                    {
                        if (its == path || !PurrKeptMeshes.IsPrefab(its)) continue;
                        if (!having.TryGetValue(its, out var users)) having[its] = users = new List<string>();
                        users.Add(path);
                    }
                }
                var found = new List<string>();
                var seen = new HashSet<string> { prefab };
                void After(string path)
                {
                    if (!having.TryGetValue(path, out var users)) return;
                    foreach (var user in users)
                    {
                        if (!seen.Add(user)) continue;
                        After(user);
                        found.Add(user);
                    }
                }
                After(prefab);
                found.Reverse();
                return found;
            }

            // The components as a file has them of the prefabs in it; `Users` has it after each of those
            void NumbersOf(string path)
            {
                var its = numbers[path] = new List<Number>();
                var file = files[path] = Read(path);
                if (file == null) return;
                foreach (var instance in file.instances)
                {
                    foreach (var one in Of(instance.source))
                    {
                        its.Add(new Number
                        {
                            swap = one.swap, old = Inherited(one.old, instance.number), now = Inherited(one.now, instance.number),
                            guid = instance.source, sourceOld = one.old, sourceNow = one.now, instance = instance.number,
                        });
                    }
                }
                // One the file names has its number written, which an old file's can have otherwise
                foreach (var part in file.parts.Values)
                {
                    if (!part.stripped || !file.Names(part, "m_CorrespondingSourceObject", out var source, out var guid) || !file.Names(part, "m_PrefabInstance", out var instance, out _)) continue;
                    var one = its.Find(number => number.guid == guid && number.sourceOld == source && number.instance == instance);
                    if (one != null) one.old = part.number;
                }
            }

            List<Number> Of(string guid) =>
                !string.IsNullOrEmpty(guid) && numbers.TryGetValue(AssetDatabase.GUIDToAssetPath(guid), out var its) ? its : none;

            static readonly List<Number> none = new List<Number>();

            Component Asset(string path, long number)
            {
                if (!assets.TryGetValue(path, out var its)) assets[path] = its = ComponentsOf(path);
                return its.TryGetValue(number, out var found) && found != null ? found : null;
            }

            // The file's bytes as they are: a mark of the encoding stays the first character, and bytes that are none of the
            // encoding's are an error, not another character
            static readonly Encoding exact = new UTF8Encoding(false, true);

            Written Read(string path)
            {
                try
                {
                    var bytes = File.ReadAllBytes(FileUtil.GetPhysicalPath(path));
                    if (Encoding.ASCII.GetString(bytes, 0, Math.Min(bytes.Length, 8)).Contains("%YAML")) return new Written(path, exact.GetString(bytes)); // (after a mark of the encoding, if it has one)
                    if (!back) Lost(path, "it isn't saved as text (Project Settings > Editor > Asset Serialization)");
                }
                catch (DecoderFallbackException)
                {
                    if (!back) Lost(path, "it has characters that aren't UTF-8");
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    if (!back) Lost(path, e.Message);
                }
                return null;
            }

            bool Write(Written file)
            {
                try
                {
                    if (file.path.StartsWith("Packages/", StringComparison.Ordinal)
                        && !(UnityEditor.PackageManager.PackageInfo.FindForAssetPath(file.path)?.source is UnityEditor.PackageManager.PackageSource.Embedded or UnityEditor.PackageManager.PackageSource.Local))
                        throw new UnauthorizedAccessException("it's in a package Unity downloaded");
                    if (!AssetDatabase.MakeEditable(file.path)) throw new UnauthorizedAccessException("version control didn't check it out");
                    Put(FileUtil.GetPhysicalPath(file.path), exact.GetBytes(file.Result()));
                    kept.Add(file.path);
                    return true;
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    if (!back) Lost(file.path, e.Message, file.changed);
                    return false;
                }
            }

            // The file is what it was or all that is written, also where the editor ends in the middle: it's written beside it,
            // where Unity takes no .tmp for an asset, and takes its place once the disk has it
            static void Put(string path, byte[] bytes)
            {
                if (new FileInfo(path).IsReadOnly) throw new UnauthorizedAccessException("it's read-only"); // (not every system asks that of a file that is replaced)
                var beside = path + ".purr.tmp";
                try
                {
                    using (var stream = new FileStream(beside, FileMode.Create, FileAccess.Write))
                    {
                        stream.Write(bytes, 0, bytes.Length);
                        stream.Flush(true);
                    }
                    for (var tried = 0; ; tried++)
                    {
                        try
                        {
                            File.Replace(beside, path, null);
                            break;
                        }
                        catch (IOException) when (tried < 50 && File.Exists(path)) // Windows Search or a virus scanner has it open for a moment
                        {
                            Thread.Sleep(20);
                        }
                    }
                }
                catch (IOException) when (!File.Exists(path) && File.Exists(beside))
                {
                    File.Move(beside, path); // (Windows can fail with the old one gone already: this one is whole)
                }
                catch
                {
                    File.Delete(beside);
                    throw;
                }
            }

            // (what it had stays in the file, as Unity leaves it: undone, it's there again)
            void Lost(string path, string why, IEnumerable<string> names = null) =>
                Debug.LogWarning($"Purr: {path} can't be changed: {why.TrimEnd('.')}. What it changed on {(names == null ? $"{prefab}'s components" : string.Join(", ", names.Distinct()))} isn't on the new ones. " +
                                 "To keep it, undo, fix that and convert again.", AssetDatabase.LoadMainAssetAtPath(path));

            // What one instance of a prefab changed on the components, written for the new ones too
            void Rewrite(Written file, Part instance)
            {
                var its = Of(instance.source);
                if (its.Count == 0) return;
                var old = its.ToDictionary(one => back ? one.now : one.old);
                var start = file.text.IndexOf("\n    m_Modifications:", instance.at, instance.end - instance.at, StringComparison.Ordinal);
                var end = file.text.IndexOf("\n    m_RemovedComponents:", instance.at, instance.end - instance.at, StringComparison.Ordinal);
                if (start < 0 || end < 0) return;
                var found = new List<Match>();
                var has = new HashSet<(long, string)>();
                for (var change = changes.Match(file.text, start, end + 1 - start); change.Success; change = change.NextMatch())
                {
                    if (change.Groups["guid"].Value != instance.source) continue;
                    found.Add(change);
                    has.Add((long.Parse(change.Groups["number"].Value, CultureInfo.InvariantCulture), change.Groups["path"].Value));
                }
                foreach (var change in found)
                {
                    if (!old.TryGetValue(long.Parse(change.Groups["number"].Value, CultureInfo.InvariantCulture), out var one)) continue;
                    var path = change.Groups["path"].Value;
                    if (back)
                    {
                        file.Edit(change.Index, change.Length, one.swap.Moves(path) ? Change(change, one.old, path, change.Groups["object"].Value) : "");
                        continue;
                    }
                    SayTensor(one, path, change.Groups["value"].Value.Trim(), file.path);
                    var now = one.swap.Its(path);
                    if (now == null || has.Contains((one.now, now))) continue;
                    file.changed.Add($"{NameOf(file, instance, one)}'s {one.swap.type}");
                    var named = change.Groups["object"].Value;
                    if (!change.Groups["other"].Success) named = Named(file, instance, one, long.Parse(change.Groups["named"].Value, CultureInfo.InvariantCulture));
                    var with = Change(change, one.now, now, named);
                    if (one.swap.Moves(path)) file.Edit(change.Index, change.Length, with);
                    else file.Edit(change.Index + change.Length, 0, with);
                }
                // A component taken off the instance stays off, and one the instance has of its own, on an object that can
                // have no other, stays the one
                var last = file.text.IndexOf("\n    m_", end + 1, instance.end - end - 1, StringComparison.Ordinal);
                if (last < 0) last = instance.end - 1;
                var off = new List<Number>();
                bool left = false, taken = false; // Others' removals, and those written for the new ones, taken out again
                for (var removal = removals.Match(file.text, end, last + 1 - end); removal.Success; removal = removal.NextMatch())
                {
                    var known = removal.Groups[2].Value == instance.source && old.TryGetValue(long.Parse(removal.Groups[1].Value, CultureInfo.InvariantCulture), out var one) ? one : null;
                    left |= known == null;
                    taken |= known != null && back;
                    if (known != null && back) file.Edit(removal.Index, removal.Length, "");
                    else if (known != null) off.Add(known);
                }
                var head = end + "\n    m_RemovedComponents:".Length;
                if (!back)
                {
                    off.AddRange(its.Where(one => !off.Contains(one) && HasItsOwn(file, instance, one)));
                    if (off.Count == 0) return;
                    if (string.CompareOrdinal(file.text, head, " []", 0, 3) == 0) file.Edit(head, 3, "");
                    var below = file.text.IndexOf('\n', head) + 1;
                    var ending = file.text[below - 2] == '\r' ? "\r\n" : "\n";
                    file.Edit(below, 0, string.Concat(off.Select(one => $"    - {{fileID: {one.now.ToString(CultureInfo.InvariantCulture)}, guid: {instance.source}, type: 3}}{ending}")));
                    return;
                }
                if (taken && !left) file.Edit(head, 0, " []"); // (as Unity writes none)
                foreach (var one in numbers[file.path])
                {
                    if (one.instance == instance.number && file.parts.TryGetValue(one.now, out var part) && part.stripped) file.Edit(part.at, part.end - part.at, "");
                }
            }

            bool HasItsOwn(Written file, Part instance, Number one)
            {
                if (!(Asset(AssetDatabase.GUIDToAssetPath(instance.source), one.now) is MonoBehaviour made) || !IsAlone(made)) return false;
                AssetDatabase.TryGetGUIDAndLocalFileIdentifier(MonoScript.FromMonoBehaviour(made), out string script, out long _);
                AssetDatabase.TryGetGUIDAndLocalFileIdentifier(made.gameObject, out string _, out long on);
                return file.parts.Values.Any(part => part.stripped && part.type == "GameObject"
                    && file.Names(part, "m_CorrespondingSourceObject", out var number, out var guid) && number == on && guid == instance.source
                    && file.Names(part, "m_PrefabInstance", out var its, out _) && its == instance.number
                    && file.On(part).Any(c => c.type == "MonoBehaviour" && file.Names(c, "m_Script", out _, out var its) && its == script));
            }

            static bool IsAlone(Component c) => Attribute.IsDefined(c.GetType(), typeof(DisallowMultipleComponent), true);

            // A change as it's written, of another component and field: its line endings and all else stay
            static string Change(Match change, long number, string path, string named)
            {
                var text = new StringBuilder(change.Value);
                foreach (var (group, with) in new[] { ("object", named), ("path", path), ("number", number.ToString(CultureInfo.InvariantCulture)) }) // (the last first)
                {
                    var its = change.Groups[group];
                    text.Remove(its.Index - change.Index, its.Length).Insert(its.Index - change.Index, with);
                }
                return text.ToString();
            }

            readonly HashSet<(string, long)> named = new HashSet<(string, long)>(); // The new ones a file names, written in it

            // An object of the file's a joint was told to hold to: the body's replacement, which the file then has a part
            // for as it has one for anything of a prefab's it names
            string Named(Written file, Part instance, Number joint, long number)
            {
                if (number == 0) return "{fileID: 0}";
                var one = numbers[file.path].Find(its => its.old == number);
                var made = one == null ? null : Asset(prefab, one.swap.now) as MonoBehaviour;
                if (made == null)
                {
                    if (file.parts.TryGetValue(number, out var other) && PurrBodies.IsBody(other.type))
                        SayApart(file.path, NameOf(file, instance, joint), "Purr" + joint.swap.type, NameOf(file, other), other.type, true);
                    return "{fileID: 0}";
                }
                if (!file.parts.ContainsKey(one.now) && named.Add((file.path, one.now)))
                {
                    AssetDatabase.TryGetGUIDAndLocalFileIdentifier(MonoScript.FromMonoBehaviour(made), out string script, out long its);
                    file.Append(string.Join(file.line,
                        $"--- !u!114 &{one.now.ToString(CultureInfo.InvariantCulture)} stripped", "MonoBehaviour:",
                        $"  m_CorrespondingSourceObject: {{fileID: {one.sourceNow.ToString(CultureInfo.InvariantCulture)}, guid: {one.guid}, type: 3}}",
                        $"  m_PrefabInstance: {{fileID: {one.instance.ToString(CultureInfo.InvariantCulture)}}}", "  m_PrefabAsset: {fileID: 0}", "  m_GameObject: {fileID: 0}",
                        "  m_Enabled: 1", "  m_EditorHideFlags: 0", $"  m_Script: {{fileID: {its.ToString(CultureInfo.InvariantCulture)}, guid: {script}, type: 3}}", "  m_Name: ", "  m_EditorClassIdentifier: ", ""));
                }
                return $"{{fileID: {one.now.ToString(CultureInfo.InvariantCulture)}}}";
            }

            // The name of the object a component is on: the file's own, or its prefab's
            string NameOf(Written file, Part component)
            {
                var on = component.stripped ? component : file.At(component, "m_GameObject");
                if (on != null && !on.stripped) return file.Name(on);
                if (on == null || !file.Names(on, "m_CorrespondingSourceObject", out var number, out var guid)) return "an object";
                return NameIn(file, file.At(on, "m_PrefabInstance"), on.type == "GameObject" ? ObjectOf(guid, number) : Asset(AssetDatabase.GUIDToAssetPath(guid), number)?.gameObject);
            }

            // (`one` as the instance's prefab has it, or as the file does)
            string NameOf(Written file, Part instance, Number one) =>
                NameIn(file, instance, Asset(AssetDatabase.GUIDToAssetPath(instance.source), one.instance == instance.number ? one.sourceNow : one.now)?.gameObject);

            // An object of a prefab's as an instance of it in the file names it: a variant's root has its own name
            static string NameIn(Written file, Part instance, GameObject o)
            {
                if (o == null) return "an object";
                if (instance == null || !AssetDatabase.TryGetGUIDAndLocalFileIdentifier(o, out string guid, out long number)) return o.name;
                for (var change = changes.Match(file.text, instance.at, instance.end - instance.at); change.Success; change = change.NextMatch())
                {
                    if (change.Groups["path"].Value == "m_Name" && change.Groups["guid"].Value == guid && change.Groups["number"].Value == number.ToString(CultureInfo.InvariantCulture)) return change.Groups["value"].Value.Trim();
                }
                return o.name;
            }

            GameObject ObjectOf(string guid, long number)
            {
                var path = AssetDatabase.GUIDToAssetPath(guid);
                Asset(path, 0);
                foreach (var c in assets[path].Values)
                {
                    if (c is Transform && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(c.gameObject, out string _, out long its) && its == number) return c.gameObject;
                }
                return null;
            }

            // The file's own joints and wheels of Unity's on one of the bodies: a joint that holds to it or is on its
            // object, a wheel that holds it up
            void SayOwn(Written file)
            {
                var bodies = numbers[file.path].Where(one => PurrBodies.IsBody(one.swap.type) && !one.swap.idle).ToList();
                if (bodies.Count == 0) return;
                foreach (var part in file.parts.Values)
                {
                    if (part.stripped || !PurrBodies.IsJointOrWheel(part.type)) continue;
                    var to = file.At(part, "m_ConnectedBody") ?? file.At(part, "m_ConnectedRigidBody");
                    var holds = to == null ? null : bodies.Find(one => one.old == to.number);
                    if (holds != null)
                    {
                        SayApart(file.path, NameOf(file, part), part.type, NameOf(file, file.parts[holds.instance], holds), holds.swap.type, true);
                        continue;
                    }
                    var body = BodyOf(file, part, part.type == "WheelCollider", out var name);
                    if (body != null) SayApart(file.path, NameOf(file, part), part.type, name, body.swap.type, false);
                }
            }

            // The body a component of the file's own is on, or a wheel under, where it's one of the package's now
            Number BodyOf(Written file, Part component, bool above, out string name)
            {
                name = null;
                var on = file.At(component, "m_GameObject");
                for (var times = 0; on != null && times < 1000; times++)
                {
                    if (on.stripped)
                    {
                        if (!file.Names(on, "m_CorrespondingSourceObject", out var number, out var guid)) return null;
                        var its = on.type == "GameObject" ? ObjectOf(guid, number) : Asset(AssetDatabase.GUIDToAssetPath(guid), number)?.gameObject;
                        for (var at = its != null ? its.transform : null; at != null; at = above ? at.parent : null)
                        {
                            foreach (var c in at.GetComponents<Component>())
                            {
                                if (c != null && PurrBodies.IsBody(c.GetType().Name)) return null;
                                var body = Of(guid).Find(one => PurrBodies.IsBody(one.swap.type) && !one.swap.idle && Asset(AssetDatabase.GUIDToAssetPath(guid), one.now) == c);
                                if (c == null || body == null) continue;
                                name = NameIn(file, file.At(on, "m_PrefabInstance"), c.gameObject);
                                return body;
                            }
                        }
                        return null;
                    }
                    if (!above || file.On(on).Any(part => PurrBodies.IsBody(part.type))) return null;
                    var place = file.On(on).FirstOrDefault(part => part.type is "Transform" or "RectTransform");
                    var parent = file.At(place, "m_Father");
                    on = parent == null ? null : parent.stripped ? parent : file.At(parent, "m_GameObject");
                }
                return null;
            }

            readonly HashSet<string> said = new HashSet<string>();

            void SayApart(string where, string name, string type, string body, string kind, bool connected)
            {
                var ours = type.StartsWith("Purr", StringComparison.Ordinal);
                var text = $"Purr: in {(string.IsNullOrEmpty(where) ? "the open scene" : where)}, {name}'s {type} " +
                           (ours ? $"is disconnected: its Connected Body, {body}'s {kind}, is Unity's. Open it, use Make Bodies Simulated on {body}"
                                 : $"is Unity's, but {body}'s {kind} is a Purr{kind} now. Open it, use Make Bodies Simulated on {name}") +
                           (connected ? $", then set {name}'s Connected Body to {body} again." : ".");
                if (said.Add(text)) Debug.LogWarning(text, AssetDatabase.LoadMainAssetAtPath(where));
            }

            // (as PurrBodies says of the prefab's own)
            void SayTensor(Number one, string path, string value, string where)
            {
                if (path != "m_ImplicitTensor" || value != "0") return;
                Debug.LogWarning($"Purr: {where} has {Asset(prefab, one.swap.now)?.name}'s Rigidbody with a custom Inertia Tensor, which isn't supported. Its PurrRigidbody computes it from its colliders. " +
                                 "Change the colliders to adjust it.", AssetDatabase.LoadMainAssetAtPath(where));
            }

            // The same of a scene that is open, or of a prefab in Prefab Mode, in its objects
            void InOpen(Scene scene, string path)
            {
                var changed = false;
                foreach (var root in Instances(scene))
                {
                    var source = SourceOf(root);
                    if (!numbers.TryGetValue(source, out var its) || its.Count == 0) continue;
                    changed |= InInstance(root, source, its, path);
                }
                foreach (var one in PurrReplaced.instance.held)
                {
                    if (one.on == null || one.to == null || one.on.scene != scene || AssetDatabase.GUIDToAssetPath(one.prefab) != prefab) continue;
                    changed |= Join(one, path);
                }
                if (!back && scene.IsValid()) SayOwn(scene, path);
                if (!changed) return;
                EditorSceneManager.MarkSceneDirty(scene);
                open.Add(string.IsNullOrEmpty(path) ? "the open scene" : path);
            }

            // What one instance changed: Unity still says it of the components that went, and writes it for the new ones as
            // their values are set, as in the Inspector
            bool InInstance(GameObject root, string source, List<Number> its, string where)
            {
                var guid = AssetDatabase.AssetPathToGUID(source);
                InOrder(root);
                var found = new List<(Number one, bool now, string path, string value, Object other)>();
                using (var instance = new SerializedObject(PrefabUtility.GetPrefabInstanceHandle(root)))
                {
                    var list = instance.FindProperty("m_Modification.m_Modifications");
                    for (var i = 0; list != null && i < list.arraySize; i++)
                    {
                        var change = list.GetArrayElementAtIndex(i);
                        var target = change.FindPropertyRelative("target");
                        var known = Target(target, out var from, out var number);
                        if (known ? from != guid : source != prefab) continue;
                        var now = false;
                        var one = its.Find(each => known ? each.old == number : Is(target, each.swap.unitys));
                        if (one == null)
                        {
                            now = true;
                            one = its.Find(each => known ? each.now == number : Is(target, each.swap.Made));
                        }
                        if (one != null) found.Add((one, now, change.FindPropertyRelative("propertyPath").stringValue, change.FindPropertyRelative("value").stringValue, change.FindPropertyRelative("objectReference").objectReferenceValue));
                    }
                }
                var on = On(root);
                Component Of(long number) => Asset(source, number) is Component c && on.TryGetValue(c, out var live) ? live : null;
                var changed = false;
                foreach (var (one, isNow, path, value, other) in found)
                {
                    if (isNow != back) continue;
                    if (back)
                    {
                        if (one.swap.Moves(path)) changed |= Set(Of(one.old), path, value, other);
                        continue;
                    }
                    SayTensor(one, path, value, where);
                    var made = Of(one.now);
                    var now = one.swap.Its(path);
                    if (made == null || now == null) continue;
                    var named = other;
                    if (other is Component body && PurrBodies.IsBody(body.GetType().Name))
                    {
                        named = PurrBodies.TwinOn(body);
                        if (named == null) SayApart(where, made.name, "Purr" + one.swap.type, body.name, body.GetType().Name, true);
                    }
                    if (!found.Any(its => its.now && its.one == one && its.path == now)) changed |= Set(made, now, value, named); // (else it's done, and made again by Redo)
                    if (!one.swap.Moves(path) || !(Of(one.old) is Component idle)) continue;
                    using var fields = new SerializedObject(idle);
                    PrefabUtility.RevertPropertyOverride(fields.FindProperty(path), InteractionMode.AutomatedAction);
                }
                // Those it had: with the changes of several components among each other in its list, Unity gives one of them
                // only some of its own, and says the prefab's values of the rest as the first is set
                foreach (var (one, isNow, path, value, other) in found)
                {
                    if ((isNow || !one.swap.Moves(path)) && Of(isNow ? one.now : one.old) is Component c && !Has(c, path, value, other)) changed |= Set(c, path, value, other);
                }
                // A component taken off the instance stays off, and one the instance has of its own, on an object that can
                // have no other, stays the one
                foreach (var one in its.AsEnumerable().Reverse())
                {
                    var c = Of(back ? one.old : one.now);
                    if (c == null) continue;
                    if (!IsOff(root, source, one) && (back || !HasItsOwn(root, PrefabUtility.GetCorrespondingObjectFromSource(c)))) continue;
                    Object.DestroyImmediate(c);
                    changed = true;
                }
                return changed;
            }

            // Unity has an instance's changes in the order of their objects' numbers, and looks by halves for the place of a
            // new one. An object destroyed in the prefab's asset has no number any more: with its changes among the others,
            // those of a new component can come to be in two places, and as the prefab is saved again Unity keeps one part
            // and gives the rest the prefab's values. So those of the ones that went are put last, before any is written
            static void InOrder(GameObject root)
            {
                var changes = PrefabUtility.GetPropertyModifications(root);
                if (changes == null || changes.All(change => change.target != null)) return;
                var gone = PurrReplaced.instance.swaps.SelectMany(swap => new[] { swap.unitys, swap.Made }).Where(c => !(c is null)).ToLookup(c => Id(c));
                using (var instance = new SerializedObject(PrefabUtility.GetPrefabInstanceHandle(root)))
                {
                    var list = instance.FindProperty("m_Modification.m_Modifications");
                    if (list == null || list.arraySize != changes.Length) return;
                    for (var i = 0; i < changes.Length; i++)
                    {
                        if (changes[i].target != null) continue;
                        // (Unity says none for one that went, and forgets which it was if it's given that: an Undo needs it, and
                        // another's may come back too, as a script that's missing)
                        var id = Id(list.GetArrayElementAtIndex(i).FindPropertyRelative("target"));
                        changes[i].target = gone[id].FirstOrDefault();
                        if (changes[i].target is null && id != default) return;
                    }
                }
                PrefabUtility.SetPropertyModifications(root, changes.OrderBy(change => change.target == null).ToArray());
            }

            // ("inf", or "Infinity")
            static double Real(string value) => double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out var number) ? number
                : value.StartsWith("-", StringComparison.Ordinal) ? double.NegativeInfinity : double.PositiveInfinity;

            // Whether a field is what Unity says it was changed to. (An object that went is said to be none: Join gives it back)
            static bool Has(Component c, string path, string value, Object named)
            {
                using var fields = new SerializedObject(c);
                var field = fields.FindProperty(path);
                switch (field?.propertyType)
                {
                    case SerializedPropertyType.Float: return field.floatValue == (float)Real(value);
                    case SerializedPropertyType.Boolean: return field.boolValue == (value != "0");
                    case SerializedPropertyType.ObjectReference: return named == null || field.objectReferenceValue == named;
                    case SerializedPropertyType.Integer:
                    case SerializedPropertyType.Enum:
                    case SerializedPropertyType.LayerMask: return !long.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out var whole) || field.longValue == whole;
                    default: return true;
                }
            }

            // Sets a field to a value as Unity writes it in text. Unity keeps it as the instance's own where it's another
            // than the prefab's: one that is the same is made another first
            static bool Set(Component c, string path, string value, Object named)
            {
                if (c == null) return false;
                using var fields = new SerializedObject(c);
                var field = fields.FindProperty(path);
                if (field == null) return false;
                for (var times = 0; times < 2; times++)
                {
                    var other = times == 0;
                    switch (field.propertyType)
                    {
                        case SerializedPropertyType.Float:
                            var number = Real(value);
                            field.doubleValue = !other ? number : double.IsInfinity(number) ? 0 : number + 1;
                            break;
                        case SerializedPropertyType.Boolean: field.boolValue = value != "0" != other; break;
                        case SerializedPropertyType.ObjectReference: field.objectReferenceValue = other ? null : named; break;
                        case SerializedPropertyType.Integer:
                        case SerializedPropertyType.Enum:
                        case SerializedPropertyType.LayerMask:
                            if (!long.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out var whole)) return false;
                            field.longValue = other ? whole ^ 1 : whole;
                            break;
                        default: return false;
                    }
                    fields.ApplyModifiedPropertiesWithoutUndo();
                }
                return true;
            }

            // A joint of the scene's holds to the body's replacement, where the joint has one too, or as both are back to
            // the body. One of Unity's own beside the package's body can't, and is said
            bool Join(Held one, string where)
            {
                var type = back ? one.joint : "Purr" + one.joint;
                var joint = one.on.GetComponents<Component>().Where(c => c != null && c.GetType().Name == type).ElementAtOrDefault(one.index);
                var body = one.to.GetComponent(back ? one.body : "Purr" + one.body);
                if (joint == null || body == null)
                {
                    if (!back && joint == null) SayApart(where, one.on.name, one.joint, one.to.name, one.body, true);
                    return false;
                }
                using var its = new SerializedObject(joint);
                var to = its.FindProperty("m_ConnectedBody") ?? its.FindProperty("m_ConnectedRigidBody");
                if (to == null || to.objectReferenceValue == body) return false;
                to.objectReferenceValue = body;
                return its.ApplyModifiedPropertiesWithoutUndo();
            }

            void SayOwn(Scene scene, string where)
            {
                foreach (var c in All(scene))
                {
                    if (!PurrBodies.IsJointOrWheel(c.GetType().Name) || PrefabUtility.GetCorrespondingObjectFromSource(c) != null) continue;
                    if (PurrBodies.IsJoint(c) && PurrReplaced.instance.held.Any(one => one.on == c.gameObject)) continue; // (Join says it)
                    for (var at = c.transform; at != null; at = PurrBodies.IsJoint(c) ? null : at.parent)
                    {
                        var body = at.GetComponents<Component>().FirstOrDefault(its => its != null && (PurrBodies.IsBody(its.GetType().Name) || Swapped(its)));
                        if (body == null) continue;
                        if (Swapped(body)) SayApart(where, c.name, c.GetType().Name, body.name, body.GetType().Name.Substring("Purr".Length), false);
                        break;
                    }
                }
            }

            bool Swapped(Component c)
            {
                if (!(c is MonoBehaviour)) return false;
                for (Object at = PrefabUtility.GetCorrespondingObjectFromSource(c); at != null; at = PrefabUtility.GetCorrespondingObjectFromSource(at))
                {
                    if (AssetDatabase.GetAssetPath(at) == prefab && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(at, out string _, out long number))
                        return numbers[prefab].Any(one => one.now == number && PurrBodies.IsBody(one.swap.type) && !one.swap.idle);
                }
                return false;
            }
        }
    }
}
