// Runs only in the project made by unity/tests/shared.mjs. A failed Unity compile must
// not strand the editor with stale signatures or prevent the external fix being detected.
using System.IO;
using UnityEditor;
using UnityEngine;
using PurrNet.Cheetah.Editor;

public static class SharedProbe
{
    const string Library = "../combat/Combat.purr";
    const string Data = "Packages/dev.purrnet.cheetah.generated/PurrGameData.cs";
    static double started, wrote;
    static string original;
    static int stage;
    static string pending;
    const string Manifest = "../combat/purr.packages";
    const string Extra = "../combat/extra.h";

    public static void Run()
    {
        // Wait until Unity has imported any files left by the initial batch build.
        EditorApplication.update += Begin;
        started = EditorApplication.timeSinceStartup;
    }

    static void Begin()
    {
        if (PurrBuild.Building || EditorApplication.isUpdating || EditorApplication.isCompiling ||
            EditorApplication.timeSinceStartup - started < 1.5) return;
        EditorApplication.update -= Begin;
        original = File.ReadAllText(Library);
        AssetDatabase.DisallowAutoRefresh();
        EditorApplication.update += Check;
        started = EditorApplication.timeSinceStartup;
        // An external editor can replace a file multiple times during one debounce.
        for (int i = 0; i < 10; i++)
            File.WriteAllText(Library, original.Replace("CalculateDamage", "Damage" + i) + "\nint NewFunc() { return 1; }\n");
    }

    static void Check()
    {
        double ms = (EditorApplication.timeSinceStartup - started) * 1000;
        if (ms > 60000)
        {
            Debug.LogError($"Shared package timed out at step {stage}. {PurrBuild.Describe()}");
            File.WriteAllText(Library, original);
            EditorApplication.Exit(1);
            return;
        }
        if (PurrBuild.Building && stage == 2)
        {
            Debug.Log($"Shared C seen in {(EditorApplication.timeSinceStartup - wrote) * 1000:F0} ms");
            File.Delete(Extra);
            stage = 3;
        }
        if (PurrBuild.Building) return;
        string data;
        try { data = File.ReadAllText(Data); }
        catch (IOException) { return; } // The compiler is replacing the file.
        if (stage == 0 && data.Contains(" Damage9(") && data.Contains(" NewFunc(") &&
            data.Contains(" CreateStats(") && !data.Contains(" CalculateDamage("))
        {
            File.WriteAllText("../renamed.cs", data);
            Debug.Log($"Shared rename in {ms:F0} ms");
            stage = 1;
        }
        if (stage == 1 && EditorUtility.scriptCompilationFailed)
        {
            // A package's C is what the build made of it too, and no Purr says it changed. (Here, where the scripts don't
            // compile: once they do the domain is made again, and this with it)
            wrote = EditorApplication.timeSinceStartup;
            File.WriteAllText(Extra, "/* saved */\n");
            stage = 2;
        }
        if (stage == 3)
        {
            // Syncing a checkout may deliver the manifest before a new package directory exists.
            pending = "rules" + System.Guid.NewGuid().ToString("N");
            File.WriteAllText(Manifest, "package Combat\n../" + pending + "\n");
            stage = 4;
        }
        if (stage == 4 &&
            File.ReadAllText("Library/Purr/reads.json").Contains(pending))
        {
            Directory.CreateDirectory("../" + pending);
            File.WriteAllText("../" + pending + "/purr.packages", "package Bonus\n");
            File.WriteAllText("../" + pending + "/points.purr", "namespace Bonus;\nint Points() { return 7; }\n");
            stage = 5;
        }
        if (stage == 5 && data.Contains(" Points("))
        {
            started = EditorApplication.timeSinceStartup;
            File.WriteAllText(Manifest, "package Combat\n");
            File.WriteAllText(Library, original);
            stage = 6;
        }
        if (stage == 6 && !data.Contains(" Points(") && data.Contains(" CalculateDamage(") && !data.Contains(" NewFunc(") && !data.Contains(" Damage9("))
        {
            Debug.Log($"Shared repair in {ms:F0} ms");
            File.Delete("../" + pending + "/points.purr");
            File.Delete("../" + pending + "/purr.packages");
            Directory.Delete("../" + pending);
            EditorApplication.update -= Check;
            AssetDatabase.AllowAutoRefresh();
            EditorApplication.Exit(0);
        }
    }
}
