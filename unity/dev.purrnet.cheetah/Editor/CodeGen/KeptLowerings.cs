// What each of Unity's compiles lowered, kept on this machine by a key of all it was lowered from.
//
// The lowering runs inside Unity's compile (compiler/csharp/Analyzer) and writes Library/Purr/csharp, which the game is
// built from. But Unity keeps assemblies it has compiled, on the machine, and gives one back with no compiler run where
// everything it is compiled from is as it was: Unity 7's of every assembly, Unity 6's of a package's. Nothing is lowered
// then, and Library/Purr/csharp has what another compile lowered, or in a new project nothing. So each assembly says
// which lowering is its own (UnityCompile.Key, in the code the lowering's generator adds to it), each lowering is
// kept here too, and the editor puts the one that is the assembly's in Library/Purr/csharp (PurrCSharp).
//
// Three programs need it: the compiler (compiler/csharp/Lowering, Analyzer and PortTool compile it from here), the
// post-processor and Unity's editor, whose assembly refers to this one. So it is C# 9 with nothing of Unity's, of Roslyn's
// or of Cecil's in it.

using System;
using System.IO;
using System.Linq;
using System.Text;

// The compiler keeps them from an analyzer, which is told to read and write no files
#pragma warning disable RS1035

namespace PurrNet.Cheetah.Kept
{
    // One assembly's lowering: its files, each null where it has none
    internal sealed class Lowering
    {
        // What the files' names end in after the assembly's
        internal const string KeyEnd = ".key";
        static readonly string[] ends = { ".purr", ".purr.map", ".purr.hints", ".identities.json", ".none" };

        readonly byte[][] files;

        internal Lowering(params byte[][] files)
        {
            this.files = files;
        }

        // `at` is the files' folder and the assembly's name. Null where the folder has none of it
        internal static Lowering Read(string at)
        {
            var files = ends.Select(end => File.Exists(at + end) ? File.ReadAllBytes(at + end) : null).ToArray();
            return files.All(file => file == null) ? null : new Lowering(files);
        }

        // Each file written only where its bytes change: purr builds the game again for a changed file. The key goes
        // first and comes last, so files that couldn't all be written (purr reading one) have none, and are written again.
        // `key` is null where nobody knows it
        internal bool Write(string at, string key)
        {
            var all = (key != null && KeyOf(at) == key) || KeptLowerings.Write(at + KeyEnd, null);
            for (var i = 0; i < ends.Length; i++) all &= KeptLowerings.Write(at + ends[i], files[i]);
            KeptLowerings.Write(at + KeyEnd, all && key != null ? Encoding.ASCII.GetBytes(key) : null);
            return all;
        }

        // Which lowering the files at `at` are. Null where nothing says
        internal static string KeyOf(string at)
        {
            try
            {
                return File.Exists(at + KeyEnd) && ends.Any(end => File.Exists(at + end)) ? File.ReadAllText(at + KeyEnd) : null;
            }
            catch (IOException)
            {
                return null;
            }
        }
    }

    internal static class KeptLowerings
    {
        // How the assembly says its key, in the strings of its code
        internal const string Mark = "purr-lowered:";
        internal const int KeyLength = 32;

        const int Most = 32;    // Of one assembly's name: Unity 7 keeps some fifteen of each
        const int MostDays = 30; // ...and of any, since it was last used

        // <the user's local application data>/PurrNet/Cheetah/lowered, beside the purrs the package fetches. By HOME where
        // that isn't Windows': the compiler's .NET and the editor's have other folders for it on a Mac. Null where there is none
        internal static string Folder
        {
            get
            {
                var named = Environment.GetEnvironmentVariable("PURR_LOWERED");
                if (!string.IsNullOrEmpty(named)) return named;
                var home = Path.DirectorySeparatorChar == '\\' ? Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData) : Environment.GetEnvironmentVariable("HOME");
                if (string.IsNullOrEmpty(home)) return null;
                return Path.Combine(Path.DirectorySeparatorChar == '\\' ? home : Path.Combine(home, ".local", "share"), "PurrNet", "Cheetah", "lowered");
            }
        }

        // Where the lowering `key` of `assembly` is, if it's kept
        internal static string Of(string assembly, string key) => Folder == null ? null : Path.Combine(Folder, assembly, key);

        // The lowering `key` of `assembly`, which is as old as this from now on. Null where it isn't kept
        internal static Lowering Get(string assembly, string key)
        {
            var folder = Of(assembly, key);
            if (folder == null || !Directory.Exists(folder)) return null;
            try
            {
                var kept = Lowering.Read(Path.Combine(folder, assembly));
                Directory.SetLastWriteTimeUtc(folder, DateTime.UtcNow);
                return kept;
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                return null;
            }
        }

        // Kept whole or not at all. A folder nothing can be written in keeps none: what only it had is compiled again
        internal static void Keep(string assembly, string key, Lowering what)
        {
            var folder = Of(assembly, key);
            if (folder == null) return;
            var making = folder + "." + Guid.NewGuid().ToString("N").Substring(0, 8);
            try
            {
                if (Directory.Exists(folder)) return;
                if (what.Write(Path.Combine(making, assembly), null)) Directory.Move(making, folder);
                RemoveOld(assembly);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
            }
            finally
            {
                Remove(making);
            }
        }

        // The assembly's longest unused past what is kept of each, and once a day those of every assembly nobody has
        // used for a month
        static void RemoveOld(string assembly)
        {
            foreach (var old in Directory.GetDirectories(Path.Combine(Folder, assembly)).OrderByDescending(Directory.GetLastWriteTimeUtc).Skip(Most)) Remove(old);
            var swept = Path.Combine(Folder, "swept");
            if (File.Exists(swept) && File.GetLastWriteTimeUtc(swept) > DateTime.UtcNow.AddDays(-1)) return;
            File.WriteAllText(swept, "");
            foreach (var one in Directory.GetDirectories(Folder).SelectMany(Directory.GetDirectories))
            {
                if (Directory.GetLastWriteTimeUtc(one) < DateTime.UtcNow.AddDays(-MostDays)) Remove(one);
            }
        }

        static void Remove(string folder)
        {
            try
            {
                if (Directory.Exists(folder)) Directory.Delete(folder, true);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
            }
        }

        // Written only where its bytes change, and whole; gone where there are none. False where it couldn't be
        internal static bool Write(string path, byte[] bytes)
        {
            try
            {
                if (bytes == null)
                {
                    if (File.Exists(path)) File.Delete(path);
                    return true;
                }
                if (File.Exists(path) && File.ReadAllBytes(path).SequenceEqual(bytes)) return true;
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                var next = path + ".writing";
                File.WriteAllBytes(next, bytes);
                if (File.Exists(path)) File.Delete(path);
                File.Move(next, path);
                return true;
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                return false;
            }
        }
    }
}
