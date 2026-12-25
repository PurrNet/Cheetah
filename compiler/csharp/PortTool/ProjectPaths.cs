// A script's path, whole and as the project names it

using System;
using System.IO;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    static class ProjectPaths
    {
        public static string Full(string root, string path) => Path.GetFullPath(Path.IsPathRooted(path) ? path : Path.Combine(root, path));

        // From the project's folder where it is in it, else whole
        public static string Shown(string root, string full)
        {
            string relative = Path.GetRelativePath(root, full).Replace('\\', '/');
            return relative.StartsWith("../", StringComparison.Ordinal) || Path.IsPathRooted(relative) ? full.Replace('\\', '/') : relative;
        }
    }
}
