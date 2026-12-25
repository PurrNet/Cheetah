// A Godot project's project.godot, whose Input Map the lowering reads an action's bindings from
// (Lowerer.Godot.InputMap.cs). Read here and in purr-cs, which compiles this file too: the lowering itself reads no files.

using System.Collections.Generic;

namespace PurrNet.Cheetah.CSharp
{
    public static class GodotProjectFile
    {
        // The text of the project.godot in the nearest folder at or above the C# files, or null where none has one (a
        // test's or an example's C#)
        public static string Text(IEnumerable<string> sources)
        {
            var asked = new HashSet<string>();
            foreach (var source in sources)
            {
                if (string.IsNullOrEmpty(source) || !System.IO.File.Exists(source))
                    continue; // (a generator's file has a path of its own making)
                for (var folder = System.IO.Path.GetDirectoryName(System.IO.Path.GetFullPath(source)); folder != null && asked.Add(folder); folder = System.IO.Path.GetDirectoryName(folder))
                {
                    var project = System.IO.Path.Combine(folder, "project.godot");
                    if (System.IO.File.Exists(project))
                        return System.IO.File.ReadAllText(project);
                }
            }
            return null;
        }
    }
}
