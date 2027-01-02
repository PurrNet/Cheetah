using System;
using System.Collections.Generic;
using System.IO;
using System.Threading;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEditorInternal;
using UnityEngine;
using UnityEngine.SceneManagement;
using Object = UnityEngine.Object;

namespace PurrNet.Cheetah.Editor
{
    // The scenes the editor shows with changes it hasn't saved, as purr builds them: a copy of each loaded scene that's
    // dirty, in Library/Purr/unsaved/<its path from the project's folder>, and of the untitled scene, which has no file
    // (Library/Purr/unsaved/Untitled.unity, dirty or not), which purr reads in the scene's place (read_asset in
    // compiler/cli/unity_assets.c). Written before each build the editor makes outside Play, so Play builds the scenes
    // as they are shown. A copy never outlives its reason: before a build the folder holds exactly those scenes'
    // copies, a scene saved or closed loses its copy at once, and a player's build, which is of the saved scenes, finds
    // none.
    // And so the project's settings, each in Library/Purr/unsaved/ProjectSettings (settings_text there): Unity writes a
    // change to its file only as the project is saved. A player's build finds these, as Unity gives the player the
    // settings that the editor has.
    [InitializeOnLoad]
    static class PurrUnsaved
    {
        const string Untitled = "Untitled.unity"; // purr's UNITY_UNTITLED_SCENE

        /// <summary>Where the copies are: Library/Purr/unsaved in the project.</summary>
        internal static string Folder => Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "unsaved");

        // Where a copy is saved first, to be held against the one there: purr's stamp is of the files' times, so the
        // same scene written again would be a change
        const string Fresh = "Temp/PurrUnsaved";

        // The untitled scene whose copy is there, by its Shape, in this editor's session: unchanged since, it isn't
        // saved again (a copy left by an earlier session is of another scene, and is written over)
        const string UntitledKey = "PurrNet.Cheetah.UntitledCopy";
        static readonly List<GameObject> roots = new List<GameObject>();
        static readonly List<Transform> under = new List<Transform>();
        static readonly List<Component> parts = new List<Component>();

        // The files purr reads in the project's ProjectSettings, but for the package's own, which is saved as it changes
        internal static readonly string[] Settings = { "DynamicsManager", "Physics2DSettings", "TagManager", "InputManager", "EditorBuildSettings", "NavMeshAreas" };

        static bool writing; // A copy is being saved, which Unity says as a scene saved
        static bool playing; // The scenes open and the settings are Play's, not the editor's, until Play has ended

        static PurrUnsaved()
        {
            if (PurrSettings.OnlyReads) return;
            playing = EditorApplication.isPlaying;
            EditorApplication.playModeStateChanged += change =>
            {
                if (change == PlayModeStateChange.EnteredPlayMode) playing = true;
                if (change == PlayModeStateChange.EnteredEditMode) playing = false;
            };
            EditorSceneManager.sceneSaved += scene => Gone(false);
            EditorSceneManager.sceneClosed += scene => Gone(string.IsNullOrEmpty(scene.path));
        }

        // A scene saved or closed: its copy goes now, so nothing reads it (purr run by hand meanwhile). Where it's the
        // untitled one that closed, its copy goes though another is open: the next build writes that. Any other leaves it,
        // as a level a build opens and closes for what it exports (PurrMeshes) does: that build has yet to read it.
        static void Gone(bool untitledClosed)
        {
            if (writing || playing || EditorApplication.isPlayingOrWillChangePlaymode) return;
            var keep = Open(null);
            if (untitledClosed) keep.Remove(Untitled);
            if (Prune(keep)) PurrBuild.Changed();
        }

        // Settings about to be saved: their copies go now too
        sealed class Saving : AssetModificationProcessor
        {
            static string[] OnWillSaveAssets(string[] paths)
            {
                if (PurrSettings.OnlyReads || playing || EditorApplication.isPlayingOrWillChangePlaymode) return paths;
                var removed = false;
                foreach (var path in paths) removed |= OfSettings(path) && Remove(path);
                if (removed) PurrBuild.Changed();
                return paths;
            }
        }

        /// <summary>
        /// Writes the copies of the scenes open and the settings with changes that aren't saved, and removes every other:
        /// true where what purr reads changed. Nothing is written where nothing is dirty, but the copy of an untitled
        /// scene the first time. Nothing is done while the scenes are Play's.
        /// </summary>
        internal static bool Write()
        {
            if (playing) return false;
            var copies = new List<KeyValuePair<Scene, string>>();
            var changed = Prune(Open(copies));
            foreach (var copy in copies) changed |= Copy(copy.Key, copy.Value);
            return WriteSettings() | changed; // After the scenes: Unity saves the settings as it copies one
        }

        /// <summary>The same for a player's build, which is of the scenes as they're saved: removes all of their copies.</summary>
        internal static bool WriteForPlayer()
        {
            var changed = Prune(new HashSet<string>());
            return WriteSettings() | changed;
        }

        static bool WriteSettings()
        {
            if (playing) return false;
            var changed = false;
            foreach (var settings in Settings)
            {
                var name = NameOf(settings);
                var live = AssetDatabase.LoadAllAssetsAtPath(name);
                changed |= live.Length > 0 && live[0] != null && EditorUtility.IsDirty(live[0]) ? Copy(live[0], name) : Remove(name);
            }
            return changed;
        }

        static string NameOf(string settings) => "ProjectSettings/" + settings + ".asset";
        static bool OfSettings(string name) => name.StartsWith("ProjectSettings/", StringComparison.Ordinal);

        /// <summary>The file purr reads one of the Settings from: its copy, where there is one.</summary>
        internal static string FileOf(string settings)
        {
            var copy = Path.Combine(Folder, NameOf(settings));
            return File.Exists(copy) ? copy : Path.Combine(PurrSettings.ProjectFolder, NameOf(settings));
        }

        // The copies the scenes open now have, by their paths in the folder; each scene to copy goes in `copies`
        static HashSet<string> Open(List<KeyValuePair<Scene, string>> copies)
        {
            var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var untitled = false;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (!scene.isLoaded) continue; // Unloaded in the Hierarchy: Play doesn't have it either
                string name;
                if (string.IsNullOrEmpty(scene.path))
                {
                    if (untitled) continue; // purr reads one untitled scene: a second isn't the game's
                    untitled = true;
                    name = Untitled;
                }
                else
                {
                    // purr reads the scenes of Assets alone
                    if (!scene.isDirty || !scene.path.StartsWith("Assets/", StringComparison.Ordinal)) continue;
                    name = scene.path;
                }
                names.Add(name);
                copies?.Add(new KeyValuePair<Scene, string>(scene, name));
            }
            return names;
        }

        // A newly added component in an unsaved scene isn't in the asset database yet. Only
        // checked when no game source or saved scene/prefab already calls for a build.
        internal static bool HasSimulation()
        {
            if (playing) return false;
            for (int i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (!scene.isLoaded || (!scene.isDirty && !string.IsNullOrEmpty(scene.path))) continue;
                var objects = new List<GameObject>(scene.rootCount + 1);
                var scripts = new List<MonoBehaviour>();
                var seen = new HashSet<System.Reflection.Assembly>();
                scene.GetRootGameObjects(objects);
                foreach (var root in objects)
                {
                    root.GetComponentsInChildren(true, scripts);
                    foreach (var script in scripts)
                    {
                        if (!script) continue;
                        var assembly = script.GetType().Assembly;
                        if (!seen.Add(assembly)) continue;
                        if (assembly == typeof(PurrEntity).Assembly) return true;
                        var name = assembly.GetName().Name;
                        if (name == PurrCSharp.BuiltInComponents || name == "PurrNet.Cheetah.Api" || name == "PurrNet.Cheetah.Game") return true;
                    }
                }
            }
            return false;
        }

        // Removes the scenes' copies not in `keep`: true where one went
        static bool Prune(HashSet<string> keep)
        {
            var folder = Folder;
            if (!Directory.Exists(folder)) return false;
            var removed = false;
            foreach (var file in Directory.GetFiles(folder, "*", SearchOption.AllDirectories))
            {
                var name = file.Substring(folder.Length + 1).Replace('\\', '/');
                if (!keep.Contains(name) && !OfSettings(name)) removed |= Remove(name);
            }
            return removed;
        }

        // Removes a copy, and the folder with the last one: true where there was one
        static bool Remove(string name)
        {
            var folder = Folder;
            var copy = Path.Combine(folder, name);
            if (!File.Exists(copy)) return false;
            Held(() => File.Delete(copy), copy);
            if (Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Length == 0) Held(() => Directory.Delete(folder, true), folder);
            return true;
        }

        // The untitled scene as a number: its handle's hash (an int on every Unity) and each object and component in it,
        // so what a script changes without marking the scene (an object made or destroyed, a component added or taken
        // off: a batch run's test marks nothing) is a change. A field a script sets without marking it is none.
        static int Shape(Scene scene)
        {
            unchecked
            {
                var hash = scene.GetHashCode();
                scene.GetRootGameObjects(roots);
                foreach (var root in roots)
                {
                    root.GetComponentsInChildren(true, under);
                    foreach (var place in under)
                    {
                        place.GetComponents(parts);
                        hash = hash * 31 + parts.Count;
                        foreach (var part in parts) hash = hash * 31 + (ReferenceEquals(part, null) ? 0 : part.GetHashCode());
                    }
                }
                roots.Clear();
                under.Clear();
                parts.Clear();
                return hash;
            }
        }

        // Saves a copy of `scene` as Library/Purr/unsaved/`name`, leaving the scene as it was (its path, its changes
        // still unsaved): true where the copy is new or other than the one there
        static bool Copy(Scene scene, string name)
        {
            var copy = Path.Combine(Folder, name);
            var untitled = string.IsNullOrEmpty(scene.path);
            var shape = untitled ? Shape(scene) : 0;
            if (untitled && !scene.isDirty && SessionState.GetInt(UntitledKey, 0) == shape && File.Exists(copy)) return false;
            var fresh = Fresh + "/" + name;
            var full = Path.Combine(PurrSettings.ProjectFolder, fresh);
            Directory.CreateDirectory(Path.GetDirectoryName(full));
            bool saved;
            writing = true;
            try
            {
                saved = EditorSceneManager.SaveScene(scene, fresh, true);
            }
            finally
            {
                writing = false;
            }
            if (!saved || !File.Exists(full))
            {
                Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "purr: couldn't copy the unsaved changes of {0}, so the match uses the saved scene. Save the scene to play them.",
                                     untitled ? "the untitled scene" : scene.path);
                return false;
            }
            if (untitled) SessionState.SetInt(UntitledKey, shape);
            return Put(full, name);
        }

        // ...and of settings as the editor has them, leaving them unsaved
        static bool Copy(Object settings, string name)
        {
            var fresh = Fresh + "/" + name;
            var full = Path.Combine(PurrSettings.ProjectFolder, fresh);
            Directory.CreateDirectory(Path.GetDirectoryName(full));
            var other = Object.Instantiate(settings); // Unity refuses to save the live one elsewhere
            try
            {
                InternalEditorUtility.SaveToSerializedFileAndForget(new[] { other }, fresh, true);
            }
            finally
            {
                Object.DestroyImmediate(other);
            }
            if (File.Exists(full)) return Put(full, name);
            Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "purr: couldn't copy the unsaved changes of {0}, so the match uses the saved settings. Save the project (File > Save Project) to play them.", name);
            return false;
        }

        // Puts a copy just saved, `full`, in its place: true where there was none or another
        static bool Put(string full, string name)
        {
            var copy = Path.Combine(Folder, name);
            try
            {
                if (File.Exists(copy) && Same(full, copy)) return false;
                Directory.CreateDirectory(Path.GetDirectoryName(copy));
                Held(() => File.Copy(full, copy, true), copy);
                return true;
            }
            finally
            {
                File.Delete(full);
            }
        }

        // A file purr reads is held while it does, for a moment: what's done to it is tried again a few times, and
        // the next build's Write tries again after that
        static void Held(Action act, string what)
        {
            for (var tried = 0; ; tried++)
            {
                try
                {
                    act();
                    return;
                }
                catch (Exception e) when ((e is IOException || e is UnauthorizedAccessException) && tried < 10)
                {
                    Thread.Sleep(20);
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "purr: {0} is in use by another program ({1}). The next build tries again.", what, e.Message);
                    return;
                }
            }
        }

        static bool Same(string a, string b)
        {
            var left = File.ReadAllBytes(a);
            var right = File.ReadAllBytes(b);
            if (left.Length != right.Length) return false;
            for (var i = 0; i < left.Length; i++)
            {
                if (left[i] != right[i]) return false;
            }
            return true;
        }

        /// <summary>
        /// Says a prefab open in Prefab Mode with changes that aren't saved, as Play starts: the match plays the prefab
        /// as it is saved, as Unity's own instances of it are.
        /// </summary>
        internal static void SayPrefabMode()
        {
            var stage = PrefabStageUtility.GetCurrentPrefabStage();
            if (stage == null || !stage.scene.isDirty) return;
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "purr: {0} has unsaved changes in Prefab Mode, so the match uses the saved prefab. Save it (Ctrl+S in Prefab Mode) to play them.",
                                   stage.assetPath);
        }
    }
}
