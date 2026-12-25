// Unity 6's build system: each assembly's compile is a node of a build graph, whose action names the compiler and the
// response files it was given.

using System;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    sealed class BeeBuild : BuildSystem
    {
        const string CompileNode = "Csc ";

        // Unity's action names two (`X.rsp`, then `X.rsp2`, empty in 6000.0), read in that order as csc reads them
        static readonly Regex ResponseFiles = new Regex("\"@(?<path>[^\"]+\\.rsp2?)\"");
        static readonly Regex Compiler = new Regex("(?:\"(?<path>[^\"]*[\\\\/]csc\\.dll)\")|(?<path>[^\\s\"]*[\\\\/]csc\\.dll)", RegexOptions.IgnoreCase);

        protected override string Folder => "Library/Bee";
        protected override string Pattern => "*.dag.json";

        protected override void Read(string root, JsonElement record, EditorBuild build)
        {
            foreach (var node in Items(record, "Nodes"))
            {
                string annotation = Text(node, "Annotation"), action = Text(node, "Action");
                if (annotation == null || action == null || !annotation.StartsWith(CompileNode, StringComparison.Ordinal))
                    continue;
                var responses = ResponseFiles.Matches(action).Select(m => ProjectPaths.Full(root, m.Groups["path"].Value)).ToList();
                if (responses.Count == 0 || !File.Exists(responses[0]))
                    continue;
                var compile = new Compile { Assembly = Path.GetFileNameWithoutExtension(annotation.Substring(CompileNode.Length).Split(' ')[0]) };
                foreach (var response in responses.Where(File.Exists))
                    ResponseFile.Read(root, response, compile);
                if (!compile.ForEditor)
                    continue;
                build.Editors = true;
                build.Compiles.Add(compile);
                var compiler = Compiler.Match(action);
                if (build.Roslyn == null && compiler.Success)
                    build.Roslyn = Path.GetDirectoryName(ProjectPaths.Full(root, compiler.Groups["path"].Value));
            }
        }
    }
}
