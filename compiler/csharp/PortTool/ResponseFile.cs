// A response file of csc's as Unity writes them: one argument a line, a script quoted, an option `-name:value` or
// `/name:value`.

using System;
using System.IO;
using System.Linq;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    static class ResponseFile
    {
        // Added to what `compile` has, a later option over an earlier one as csc takes them
        public static void Read(string root, string path, Compile compile)
        {
            foreach (var raw in File.ReadAllLines(path))
            {
                string line = raw.Trim();
                if (line.Length == 0)
                    continue;
                if (line[0] == '"')
                {
                    compile.Sources.Add(Unquote(line));
                    continue;
                }
                if (line[0] != '-' && line[0] != '/')
                {
                    if (line.EndsWith(".cs", StringComparison.OrdinalIgnoreCase))
                        compile.Sources.Add(line);
                    continue;
                }
                int colon = line.IndexOf(':');
                string name = (colon < 0 ? line.Substring(1) : line.Substring(1, colon - 1)).ToLowerInvariant();
                string value = colon < 0 ? "" : Unquote(line.Substring(colon + 1));
                switch (name)
                {
                    case "out":
                        compile.Assembly = Path.GetFileNameWithoutExtension(value);
                        break;
                    case "r":
                    case "reference":
                        compile.References.Add(Referenced(root, value));
                        break;
                    case "define":
                    case "d":
                        compile.Defines.AddRange(value.Split(new[] { ';', ',' }, StringSplitOptions.RemoveEmptyEntries).Select(d => d.Trim()));
                        break;
                    case "langversion":
                        compile.LangVersion = value;
                        break;
                    case "unsafe":
                    case "unsafe+":
                        compile.Unsafe = true;
                        break;
                    case "unsafe-":
                        compile.Unsafe = false;
                        break;
                }
            }
        }

        // An alias's reference names the file after `=` (`-r:Alias="C:/path.dll"`)
        static Reference Referenced(string root, string value)
        {
            int equals = value.IndexOf('=');
            bool aliased = equals > 0 && value.IndexOfAny(new[] { '/', '\\' }, 0, equals) < 0;
            return aliased
                ? new Reference(ProjectPaths.Full(root, Unquote(value.Substring(equals + 1))), value.Substring(0, equals))
                : new Reference(ProjectPaths.Full(root, value));
        }

        static string Unquote(string text)
        {
            text = text.Trim();
            return text.Length >= 2 && text[0] == '"' && text[text.Length - 1] == '"' ? text.Substring(1, text.Length - 2) : text;
        }
    }
}
