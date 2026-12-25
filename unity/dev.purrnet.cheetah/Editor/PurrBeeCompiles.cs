using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Unity 6's compiles: a node each of its build graphs (Library/Bee/<name>.dag.json), whose action runs the compiler
    // with a response file
    sealed class PurrBeeCompiles : IPurrCompiles
    {
        const string CompileNode = "Csc ";

        [Serializable]
        sealed class Graph
        {
            public Node[] Nodes;
        }

        [Serializable]
        sealed class Node
        {
            public string Annotation;
            public string Action;
            public Variable[] Env;
        }

        [Serializable]
        sealed class Variable
        {
            public string Key;
            public string Value;
        }

        sealed class CachedGraph
        {
            public long written;
            public readonly List<Node> compiles = new List<Node>();
            public readonly Dictionary<string, Node> editorByAssembly = new Dictionary<string, Node>(StringComparer.Ordinal);
        }

        static readonly Regex responseFile = new Regex("\"@(?<path>[^\"]+\\.rsp)\"");

        readonly Dictionary<string, CachedGraph> cache = new Dictionary<string, CachedGraph>(StringComparer.OrdinalIgnoreCase);

        public string Folder => "Library/Bee";

        public PurrEditorCompile Of(string assembly)
        {
            var node = Find(assembly);
            if (node == null) return null;
            var action = node.Action.Trim();
            var response = responseFile.Match(action);
            // "program" its arguments
            var quoted = action.StartsWith("\"", StringComparison.Ordinal);
            var end = quoted ? action.IndexOf('"', 1) : action.IndexOf(' ');
            var arguments = quoted ? end + 1 : end;
            return new PurrEditorCompile
            {
                program = quoted ? action.Substring(1, end - 1) : action.Substring(0, end),
                before = action.Substring(arguments, response.Index - arguments).TrimStart(),
                after = action.Substring(response.Index + response.Length),
                options = File.ReadAllLines(Whole(response)),
                environment = (node.Env ?? Array.Empty<Variable>()).Where(v => !string.IsNullOrEmpty(v.Key))
                    .Select(v => new KeyValuePair<string, string>(v.Key, v.Value ?? "")).ToArray(),
            };
        }

        static string Whole(Match response) => Path.Combine(PurrSettings.ProjectFolder, response.Groups["path"].Value);

        // The newest graph's that has it
        Node Find(string assembly)
        {
            var bee = Path.Combine(PurrSettings.ProjectFolder, Folder);
            if (!Directory.Exists(bee)) return null;
            foreach (var graph in Directory.GetFiles(bee, "*.dag.json").OrderByDescending(File.GetLastWriteTimeUtc))
            {
                var cached = Read(graph);
                if (!cached.editorByAssembly.TryGetValue(assembly, out var found))
                    cached.editorByAssembly[assembly] = found = cached.compiles.FirstOrDefault(node => IsEditors(node, assembly));
                if (found != null) return found;
            }
            return null;
        }

        CachedGraph Read(string graph)
        {
            var written = File.GetLastWriteTimeUtc(graph).Ticks;
            if (cache.TryGetValue(graph, out var cached) && cached.written == written) return cached;
            cached = new CachedGraph { written = written };
            var read = JsonUtility.FromJson<Graph>(File.ReadAllText(graph));
            foreach (var node in read?.Nodes ?? Array.Empty<Node>())
            {
                if (node.Annotation != null && node.Annotation.StartsWith(CompileNode, StringComparison.Ordinal)) cached.compiles.Add(node);
            }
            return cache[graph] = cached;
        }

        // The editor's compile of `assembly`, not a player's
        static bool IsEditors(Node node, string assembly)
        {
            var output = node.Annotation.Substring(CompileNode.Length).Split(' ')[0];
            if (!output.EndsWith("/" + assembly + ".dll", StringComparison.Ordinal) || string.IsNullOrEmpty(node.Action)) return false;
            var response = responseFile.Match(node.Action);
            return response.Success && File.Exists(Whole(response)) && File.ReadAllText(Whole(response)).Contains("-define:UNITY_EDITOR");
        }
    }
}
