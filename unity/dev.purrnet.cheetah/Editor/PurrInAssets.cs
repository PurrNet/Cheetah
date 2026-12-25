// The package copied into Assets, as an unpacked zip dropped in the Project window is. Unity compiles it there, but it is
// no package then: its purr, icons and generated code are found by the package's name. Said once an editor session,
// with a button that moves it to Packages, where an unpacked package belongs.

using System;
using System.IO;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    static class PurrInAssets
    {
        const string Asked = "PurrNet.Cheetah.InAssetsAsked";
        const string Home = "Packages/dev.purrnet.cheetah";

        // The package's folder under Assets ("Assets/dev.purrnet.cheetah"), or "" where it is a package
        internal static string Folder => folder ??= Found() ?? "";
        static string folder; // Found once: moving it reloads the scripts

        static string Found()
        {
            if (UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrInAssets).Assembly) != null) return null;
#pragma warning disable CS0618 // Unity 6000.0 has no other
            var asmdef = CompilationPipeline.GetAssemblyDefinitionFilePathFromAssemblyName("PurrNet.Cheetah.Editor");
#pragma warning restore CS0618
            if (string.IsNullOrEmpty(asmdef) || !asmdef.StartsWith("Assets/", StringComparison.Ordinal)) return null;
            return Path.GetDirectoryName(Path.GetDirectoryName(asmdef))?.Replace('\\', '/');
        }

        // What to do about it, for the build's error and Project Settings; null where there's nothing to
        internal static string Problem
        {
            get
            {
                var folder = Folder;
                if (folder == "") return null;
                // Its asmdefs lie loose in Assets: there's no folder of its own to move
                if (folder == "Assets") return $"PurrNet Cheetah is unpacked in the project's Assets folder, where it can't run. Close Unity and move its files to {Home}.";
                return $"PurrNet Cheetah is in {folder}, where it can't run. Move that folder to {Home} (Project Settings > PurrNet Cheetah has a button for it).";
            }
        }

        [InitializeOnLoadMethod]
        static void Ask()
        {
            if (Application.isBatchMode || PurrSettings.OnlyReads || SessionState.GetBool(Asked, false)) return;
            EditorApplication.delayCall += () =>
            {
                var folder = Folder;
                if (folder == "" || folder == "Assets") return;
                SessionState.SetBool(Asked, true);
                if (EditorUtility.DisplayDialog("PurrNet Cheetah is in Assets", $"It only runs as a package. Move {folder} to {Home}?", "Move", "Not Now")) Move();
            };
        }

        // Moves the folder and has Unity take it as a package. False, with why in the Console, where it can't be
        internal static bool Move()
        {
            var folder = Folder;
            if (folder == "" || folder == "Assets") return false;
            var from = Path.Combine(PurrSettings.ProjectFolder, folder);
            var to = Path.Combine(PurrSettings.ProjectFolder, Home);
            if (Directory.Exists(to))
            {
                Debug.LogError($"PurrNet Cheetah can't be moved: {Home} exists already. Delete one of the two folders.");
                return false;
            }
            try
            {
                Directory.Move(from, to);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                Debug.LogError($"PurrNet Cheetah can't be moved while Unity uses it ({e.Message.Trim()}). Close Unity, move {folder} to {Home}, and open the project again.");
                return false;
            }
            try
            {
                File.Delete(from + ".meta"); // The folder's own, which Unity would warn of
            }
            catch (IOException)
            {
                // Unity deletes it itself, with a warning
            }
            UnityEditor.PackageManager.Client.Resolve();
            AssetDatabase.Refresh();
            return true;
        }
    }
}
