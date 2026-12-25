using System;
using System.Text.RegularExpressions;
using UnityEditor;

namespace PurrNet.Cheetah.Editor
{
    // The quick fixes in the IDE: Rider, Visual Studio and VS Code offer the lowering's fixes (a mark on a message,
    // `partial`, a method made a command, and the rest of compiler/csharp/CodeFixes) at each of its errors, each with
    // fix-all in the document, the project and the solution. They are a DLL of their own beside the analyzer,
    // Runtime/Api/Analyzer/IDE~/PurrNet.Cheetah.CSharp.CodeFixes.dll, built against Roslyn's workspace API, which
    // only IDEs have: in a '~' folder Unity never imports it, so Unity's compile never sees it. The projects Unity's IDE
    // packages write for an IDE name it, next to the analyzer, in each project that runs the analyzer:
    //   <Analyzer Include=".../Runtime/Api/Analyzer/PurrNet.Cheetah.CSharp.Analyzer.dll" />
    //   <Analyzer Include=".../Runtime/Api/Analyzer/IDE~/PurrNet.Cheetah.CSharp.CodeFixes.dll" />
    // An IDE loads the fixes of every analyzer DLL a project names, and a compiler finds no analyzer in it and says
    // nothing (a build of the project in Rider or Visual Studio compiles as before).
    sealed class PurrIdeFixes : AssetPostprocessor
    {
        internal const string Analyzer = "PurrNet.Cheetah.CSharp.Analyzer.dll";
        internal const string Fixes = "PurrNet.Cheetah.CSharp.CodeFixes.dll";
        internal const string Folder = "IDE~";

        // The analyzer's item, its indentation, the folder its path names and the separator that path uses
        static readonly Regex AnalyzerItem = new Regex(
            "^(?<indent>[ \\t]*)<Analyzer Include=\"(?<folder>[^\"]*?)(?<separator>[\\\\/])" + Regex.Escape(Analyzer) + "\"\\s*/>[ \\t]*(?<end>\\r?\\n)",
            RegexOptions.Multiline | RegexOptions.IgnoreCase);

        // Called by Unity's IDE packages for each project file they write, with its text: what is returned is written
        static string OnGeneratedCSProject(string path, string content) => WithFixes(content);

        // A project's text with the fixes named on the line after the analyzer, where the project runs the analyzer
        // and doesn't name them yet; the text itself otherwise
        internal static string WithFixes(string content)
        {
            if (string.IsNullOrEmpty(content) || content.IndexOf(Fixes, StringComparison.OrdinalIgnoreCase) >= 0) return content;
            var item = AnalyzerItem.Match(content);
            if (!item.Success) return content;
            var separator = item.Groups["separator"].Value;
            var line = item.Groups["indent"].Value + "<Analyzer Include=\"" + item.Groups["folder"].Value + separator + Folder + separator + Fixes + "\" />" +
                       item.Groups["end"].Value;
            var at = item.Index + item.Length;
            return content.Substring(0, at) + line + content.Substring(at);
        }
    }
}
