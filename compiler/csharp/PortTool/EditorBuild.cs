// The last compile Unity's editor made of a project's scripts, from whichever of its build systems left the newest one.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    // An assembly a compile refers to: its whole path, and the extern alias it is known by (null: global)
    readonly record struct Reference(string Path, string Alias = null);

    // One assembly Unity's editor compiles
    sealed class Compile
    {
        public string Assembly;
        public List<string> Sources = new List<string>();     // From the project's folder, or whole
        public List<Reference> References = new List<Reference>();
        public List<string> Defines = new List<string>();
        public string LangVersion;
        public bool Unsafe;

        // A player's compiles have the player's symbols instead
        public bool ForEditor => Defines.Contains("UNITY_EDITOR");
    }

    sealed class EditorBuild
    {
        public string Record;        // The file it was read from, from the project's folder
        public string Roslyn;        // The folder of the compiler it ran (csc.dll), or null
        public List<Compile> Compiles = new List<Compile>();
        public bool Editors;         // Whether it is the editor's, though none of its assemblies may have compiled

        static readonly BuildSystem[] Systems = { new BeeBuild(), new MSBuildBuild() };

        // Null where no build system left one. A project moved to another Unity can have both systems' files. Never one
        // older than a file that can't be read, which may be of a newer compile.
        public static EditorBuild Last(string root) =>
            Systems.SelectMany(system => system.Records(root).Select(record => (system, record)))
                .OrderByDescending(found => File.GetLastWriteTimeUtc(found.record))
                .Select(found => found.system.Read(root, found.record))
                .FirstOrDefault(build => build.Editors);
    }

    // One of Unity's build systems: the files it records its compiles in, and how one is read
    abstract class BuildSystem
    {
        const int MaxDepth = 1024;

        protected abstract string Folder { get; }
        protected abstract string Pattern { get; }
        protected abstract void Read(string root, JsonElement record, EditorBuild build);

        public string[] Records(string root)
        {
            string folder = Path.Combine(root, Folder);
            return Directory.Exists(folder) ? Directory.GetFiles(folder, Pattern) : Array.Empty<string>();
        }

        public EditorBuild Read(string root, string record)
        {
            var build = new EditorBuild { Record = ProjectPaths.Shown(root, record) };
            try
            {
                using var stream = File.OpenRead(record);
                using var document = JsonDocument.Parse(stream, new JsonDocumentOptions { MaxDepth = MaxDepth });
                Read(root, document.RootElement, build);
            }
            catch (Exception e) when (e is IOException || e is JsonException || e is UnauthorizedAccessException)
            {
                throw new Refused(Program.Failed, $"{build.Record} can't be read. Unity may be writing it. Try again in a moment, or let Unity compile the project again.");
            }
            return build;
        }

        protected static string Text(JsonElement node, string name) =>
            node.ValueKind == JsonValueKind.Object && node.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String ? value.GetString() : null;

        protected static IEnumerable<JsonElement> Items(JsonElement node, string name) =>
            node.ValueKind == JsonValueKind.Object && node.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.Array
                ? value.EnumerateArray() : Enumerable.Empty<JsonElement>();
    }
}
