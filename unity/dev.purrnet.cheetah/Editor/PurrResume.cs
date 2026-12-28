using System;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Play stopped and entered again goes on with the match where it was stopped, where a developer asked for that
    // (Project Settings > PurrNet Cheetah > Resume the match in the next Play; off unless turned on) and the game
    // allows it.
    //
    // As Play ends, the match is saved as Library/Purr/resume/play.checkpoint (the world of the server this machine
    // runs, with its layout, its tick and this machine's player: purr/checkpoint.h's file, which the embed writes),
    // with what it was saved beside in play.with: the scenes the editor had open as that Play started, and what was
    // baked of the project's prefabs and scenes. As the next Play's game starts, before its first frame, the game is
    // started again from that world (purr_embed_checkpoint_go): carried over by names where the game's data changed
    // meanwhile, as a checkpoint is.
    //
    // What makes the next Play start the game from its start instead, each said in the Console as it happens:
    //   - the option is off, or Discard saved match was pressed beside it;
    //   - the match that Play ended in wasn't this machine's own alone (joined to another machine's, or one other
    //     machines can join: they wouldn't be in the match gone on with), or no game ran;
    //   - other scenes are open than when that Play started;
    //   - what was baked of the project's prefabs and scenes changed (a GameObject moved, a component's values, a
    //     field added to a component they carry): the saved world was made from the old ones;
    //   - the world can't be carried over to the game as it is now (the reason is the checkpoint's own).
    // The saved match is the project's, in Library: it outlives the editor, and goes with Library.
    [InitializeOnLoad]
    public static class PurrResume
    {
        const string Name = "play";
        const string ScenesKey = "PurrNet.Cheetah.Resume.Scenes"; // The scenes open as this Play started
        const string AskedKey = "PurrNet.Cheetah.Resume.Asked";   // This Play's first game was asked to go on
        const string ResumedKey = "PurrNet.Cheetah.Resume.Resumed";
        const string SaidKey = "PurrNet.Cheetah.Resume.Said";
        const string SavedKey = "PurrNet.Cheetah.Resume.Saved";

        /// <summary>The folder of the saved match: Library/Purr/resume.</summary>
        public static string Folder => Path.Combine(PurrLibrary.OwnFolder, "Library", "Purr", "resume");

        static string SavedFile => Path.Combine(Folder, Name + ".checkpoint");
        static string WithFile => Path.Combine(Folder, Name + ".with");

        /// <summary>Whether there is a saved match to resume.</summary>
        public static bool HasSaved => File.Exists(SavedFile);

        /// <summary>Whether the last Play resumed a saved match.</summary>
        public static bool Resumed => SessionState.GetBool(ResumedKey, false);

        /// <summary>
        /// What happened when the last Play started: what it resumed, or why it started over. Empty if there was
        /// nothing to resume.
        /// </summary>
        public static string LastSaid => SessionState.GetString(SaidKey, "");

        /// <summary>What happened when the last Play was saved, or why it wasn't. Empty if the option is off.</summary>
        public static string LastSavedSaid => SessionState.GetString(SavedKey, "");

        static PurrResume()
        {
            PurrRunner.Started -= Started;
            PurrRunner.Started += Started;
            EditorApplication.playModeStateChanged -= PlayChanged;
            EditorApplication.playModeStateChanged += PlayChanged;
        }

        static void PlayChanged(PlayModeStateChange change)
        {
            if (change == PlayModeStateChange.ExitingEditMode)
            {
                SessionState.SetBool(AskedKey, false);
                SessionState.EraseString(ScenesKey);
            }
            if (change == PlayModeStateChange.ExitingPlayMode) Save();
        }

        /// <summary>Deletes the saved match, so the next Play starts over.</summary>
        public static void Forget()
        {
            if (!Directory.Exists(Folder)) return;
            try
            {
                File.Delete(SavedFile);
                File.Delete(WithFile);
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }

        // Play ends: the match it ends in is saved, or what was saved before is forgotten (never the match of a Play
        // before the last one)
        static void Save()
        {
            SessionState.SetString(SavedKey, "");
            if (!PurrSettings.instance.resumePlay)
            {
                Forget();
                return;
            }
            var runner = PurrRunner.current;
            string why = null;
            if (runner == null || !runner.isActiveAndEnabled) why = "no game was running when Play ended";
            else if (runner.status.server == 0) why = "another machine ran the match";
            else if (runner.status.open != 0 || SessionState.GetString(ScenesKey, "").Length == 0) why = "other machines could join the match";
            if (why == null)
            {
                Directory.CreateDirectory(Folder);
                var saved = runner.SaveMatch(Folder, Name, out var made);
                if (saved)
                {
                    File.WriteAllText(WithFile, Stamp() + "\n" + SessionState.GetString(ScenesKey, ""));
                    SessionState.SetString(SavedKey, made.said);
                    return;
                }
                why = made.said;
            }
            Forget();
            var said = "purr: the next Play starts from the beginning, because the match wasn't saved: " + why +
                   " (Project Settings > PurrNet Cheetah > Resume the match in the next Play)";
            SessionState.SetString(SavedKey, said); // Kept (LastSavedSaid), and not said in the Console: nothing to fix
        }

        // A runner's match started in Play, with no frame of it run: the Play's first goes on from the saved match
        static void Started(PurrRunner runner)
        {
            if (SessionState.GetBool(AskedKey, false)) return; // One started later in the same Play is the game's own
            SessionState.SetBool(AskedKey, true);
            SessionState.SetBool(ResumedKey, false);
            SessionState.SetString(SaidKey, "");
            var scenes = OpenScenes();
            SessionState.SetString(ScenesKey, scenes);
            if (!HasSaved) return;
            if (!PurrSettings.instance.resumePlay)
            {
                Forget();
                return;
            }
            var why = ChangedSince(scenes);
            if (why == null)
            {
                if (runner.GoOnFrom(Folder, Name, out var made))
                {
                    var lost = made.lost;
                    var said = $"purr: resumed the last match from tick {made.tick}" + (made.converted != 0 ? ", converted to this build" : "") +
                               (lost.Length > 0 ? ": " + lost : "") + ". To start from the beginning, press Discard saved match before Play, or turn off Resume the match in the next Play, " +
                               "both in Project Settings > PurrNet Cheetah";
                    SessionState.SetBool(ResumedKey, true);
                    SessionState.SetString(SaidKey, said);
                    PurrBuild.Notify("Resumed the last match");
                    return;
                }
                why = made.said;
            }
            Forget();
            var fresh = "purr: Play started from the beginning: " + why;
            SessionState.SetString(SaidKey, fresh);
            PurrBuild.Notify("Play started from the beginning: " + why); // Asked to go on, so told why not: over the views
        }

        // Why the saved match isn't one to go on with here, or null: what it was saved beside is what there is now
        static string ChangedSince(string scenes)
        {
            string[] with;
            try
            {
                with = File.ReadAllText(WithFile).Split(new[] { '\n' }, 2);
            }
            catch (IOException)
            {
                return "Library/Purr/resume/play.with couldn't be read";
            }
            if (with.Length != 2) return "Library/Purr/resume/play.with is incomplete";
            if (with[1] != scenes)
            {
                return "different scenes are open (" + Listed(scenes) + ") than when that Play started (" + Listed(with[1]) + ")";
            }
            if (with[0] != Stamp()) return "prefabs or scenes changed since the match was saved";
            return null;
        }

        static string Listed(string scenes) => scenes.Length == 0 ? "none" : scenes.Replace("\n", ", ");

        // The scenes loaded, by their paths in order: as a Play starts, the ones the editor had open
        static string OpenScenes()
        {
            var paths = new string[UnityEngine.SceneManagement.SceneManager.sceneCount];
            for (var i = 0; i < paths.Length; i++)
            {
                var path = UnityEngine.SceneManagement.SceneManager.GetSceneAt(i).path;
                paths[i] = string.IsNullOrEmpty(path) ? "an untitled scene" : path;
            }
            Array.Sort(paths, StringComparer.Ordinal);
            return string.Join("\n", paths);
        }

        // What was baked of the project's prefabs and scenes, in a few bytes: which GameObject shows which entity
        // (unity.json) and every entity's values as authored (the files under prefabs), beside the game's build
        static string Stamp()
        {
            var text = new StringBuilder();
            var build = PurrLibrary.BuildFolder;
            Add(text, build, Path.Combine(build, "unity.json"));
            var baked = Path.Combine(build, "prefabs");
            if (Directory.Exists(baked))
            {
                var files = Directory.GetFiles(baked, "*", SearchOption.AllDirectories);
                Array.Sort(files, StringComparer.Ordinal);
                foreach (var file in files) Add(text, build, file);
            }
            return Hash128.Compute(text.ToString()).ToString();
        }

        static void Add(StringBuilder text, string folder, string file)
        {
            text.Append(file.Substring(folder.Length).Replace('\\', '/')).Append('|');
            try
            {
                text.Append(Hash128.Compute(File.ReadAllBytes(file)).ToString());
            }
            catch (IOException)
            {
                text.Append("unread");
            }
            text.Append('\n');
        }
    }
}
