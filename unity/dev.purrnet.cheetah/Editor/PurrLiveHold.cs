using System.IO;

namespace PurrNet.Cheetah.Editor
{
    // Library/Purr/csharp held for the match that plays. Unity 7 compiles a changed script while the game plays and
    // loads it after, so its analyzer would write under the match's builds: while the mark is there it writes nothing
    // there (UnityCompile.IsHeld, which has the same path), and what it lowered is kept as ever (KeptLowerings), for
    // PurrCSharp to put there when Play ends. An editor that ended while it played leaves the mark to the next one
    // (PurrLive.Recover).
    static class PurrLiveHold
    {
        const string MarkFile = PurrSideCompile.LiveFolder + "/held";

        static string Mark => Path.Combine(PurrSettings.ProjectFolder, MarkFile);

        internal static bool On => File.Exists(Mark);

        internal static void Hold()
        {
            if (On) return;
            Directory.CreateDirectory(Path.GetDirectoryName(Mark));
            File.WriteAllText(Mark, "A match plays on Library/Purr/csharp: Unity's compile writes nothing there until Play ends (PurrLiveHold.cs)");
        }

        internal static void Release() => File.Delete(Mark);
    }
}
