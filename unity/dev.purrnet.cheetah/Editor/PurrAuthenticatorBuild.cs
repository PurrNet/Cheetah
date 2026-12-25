using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Player;
using UnityEditor.Build.Reporting;
using UnityEditor.UnityLinker;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The game's check of who joins (`[assembly: Settings(authenticator = typeof(SteamAuth))]`) where no editor runs it:
    // beside a dedicated server, as a program of its own (compiler/csharp/Authenticator, shipped in
    // Editor/Authenticator~), and in a player whose unused code Unity strips.
    internal static class PurrAuthenticatorBuild
    {
        const int LimitSeconds = 330; // Past purr's own 5 minutes for a check to start

        // ScriptCompilationOptions.DevelopmentBuild, read by its name: Unity 7 marks it obsolete as an error (CS0619),
        // so naming it would stop the package compiling there. Where it is gone, a development build compiles as None.
        static readonly ScriptCompilationOptions DevelopmentOption =
            Enum.TryParse("DevelopmentBuild", out ScriptCompilationOptions development) ? development : ScriptCompilationOptions.None;

        /// <summary>The class the game names, or null for a game that names none.</summary>
        internal static Type Named()
        {
            // As the runtime finds it (PurrAuthenticators.Kind), by the attribute's name: this assembly doesn't
            // reference the API the game's classes derive from
            foreach (var type in TypeCache.GetTypesDerivedFrom<Attribute>())
            {
                if (type.FullName != "PurrNet.Cheetah.SettingsAttribute") continue;
                var field = type.GetField("authenticator");
                foreach (var assembly in PurrLoadedAssemblies.All)
                {
                    if (assembly.IsDynamic || !assembly.IsDefined(type, false)) continue;
                    foreach (var settings in assembly.GetCustomAttributes(type, false))
                    {
                        if (field?.GetValue(settings) is Type named) return named;
                    }
                }
            }
            return null;
        }

        /// <summary>
        /// Puts the game's check beside the built <paramref name="server"/>: `&lt;server&gt;.auth` and
        /// `&lt;server&gt;.authenticator`, where the game names one, and has <paramref name="purr"/>, which built the server
        /// and took an older build's away, start it as the server will. False with what was said, each line as a compiler
        /// writes it, when the check can't run there. For a <paramref name="linux"/> server that purr has Linux' .NET.
        /// </summary>
        internal static bool Publish(string server, bool release, string purr, bool linux, List<string> said)
        {
            var kind = Named();
            if (kind == null) return true;
            var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrAuthenticatorBuild).Assembly);
            var tool = package != null ? Path.Combine(package.resolvedPath, "Editor", "Authenticator~", "purr-auth.dll") : null;
            if (tool == null || !File.Exists(tool))
            {
                said.Add($"purr: error: {tool ?? "Editor/Authenticator~/purr-auth.dll"} is missing. {kind.Name} needs it to run beside the server. Reinstall dev.purrnet.cheetah");
                return false;
            }
            var dotnet = PurrPort.Dotnet;
            if (dotnet == null)
            {
                said.Add($"purr: error: Unity's .NET is missing from {EditorApplication.applicationContentsPath}. {kind.Name} needs it to run beside the server. Reinstall the editor in Unity Hub");
                return false;
            }
            // The scripts as a server's player has them, and not the editor's: UNITY_EDITOR isn't defined in them,
            // UNITY_SERVER is, so `#if UNITY_SERVER` keeps a secret out of every other build
            var target = linux ? BuildTarget.StandaloneLinux64 : Application.platform == RuntimePlatform.WindowsEditor ? BuildTarget.StandaloneWindows64
                : Application.platform == RuntimePlatform.OSXEditor ? BuildTarget.StandaloneOSX : BuildTarget.StandaloneLinux64;
            var compiled = Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "authenticator");
            if (Directory.Exists(compiled)) Directory.Delete(compiled, true);
            Directory.CreateDirectory(compiled);
            var settings = new ScriptCompilationSettings
            {
                target = target,
                group = BuildTargetGroup.Standalone,
                subtarget = (int)StandaloneBuildSubtarget.Server,
                options = release ? ScriptCompilationOptions.None : DevelopmentOption,
            };
            var scripts = PlayerBuildInterface.CompilePlayerScripts(settings, compiled);
            var assembly = kind.Assembly.GetName().Name + ".dll";
            if (scripts.assemblies == null || !scripts.assemblies.Contains(assembly))
            {
                said.Add(scripts.assemblies == null || scripts.assemblies.Count == 0
                    ? $"purr: error: the game's scripts don't compile for a server, so {kind.Name} can't check who joins. Fix the errors above"
                    : $"purr: error: {kind.Name} is in {assembly}, which is editor-only, so it can't check who joins a server. Move it out of the Editor folder, or to an assembly that isn't editor-only");
                return false;
            }
            var arguments = new StringBuilder($"exec \"{tool}\" --publish \"{server}\" --class \"{kind.FullName}\" --assembly \"{Path.Combine(compiled, assembly)}\"");
            foreach (var folder in PluginImporter.GetImporters(target).Select(p => Path.GetDirectoryName(Path.GetFullPath(FileUtil.GetPhysicalPath(p.assetPath)))).Distinct())
                arguments.Append($" --from \"{folder}\"");
            if (linux) arguments.Append($" --linux \"{purr}\"");
            var code = Run(dotnet, arguments.ToString(), $"can't start Unity's .NET ({dotnet}), which {kind.Name} needs", kind, said);
            if (code != 0)
            {
                if (said.Count == 0) said.Add($"purr: error: adding {kind.Name} to the server failed with exit code {code}. Build again");
                return false;
            }
            var output = new List<string>();
            // Linux' .NET runs there alone, so Unity's, of its version, tries the check of a server built elsewhere
            var with = linux && Application.platform != RuntimePlatform.LinuxEditor ? $" --with \"{dotnet}\"" : "";
            if (Run(purr, $"server-check \"{server}\"{with}", $"can't start {purr}, which tries {kind.Name}", kind, output) == 0) return true;
            File.Delete((server.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) ? server.Substring(0, server.Length - 4) : server) + ".authenticator"); // The server doesn't start with a check that can't run
            said.Add($"purr: error: {kind.Name} doesn't run beside the server:");
            said.AddRange(output.Select(line => "  " + line)); // Its own lines, of this error
            return false;
        }

        // Runs a program to its end, with what it complains of a line each in `said`: its exit code, or -1
        static int Run(string program, string arguments, string unstarted, Type kind, List<string> said)
        {
            var start = new ProcessStartInfo
            {
                FileName = program,
                Arguments = arguments,
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardErrorEncoding = new UTF8Encoding(false),
            };
            var error = new StringBuilder();
            using var process = new Process { StartInfo = start };
            process.OutputDataReceived += (_, _) => { };
            process.ErrorDataReceived += (_, e) => { if (e.Data != null) lock (error) error.Append(e.Data).Append('\n'); };
            try
            {
                PurrProcesses.Begin(process);
            }
            catch (Exception e)
            {
                said.Add($"purr: error: {unstarted}: {e.Message}");
                return -1;
            }
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            if (!process.WaitForExit(LimitSeconds * 1000))
            {
                process.Kill();
                said.Add($"purr: error: adding {kind.Name} to the server took over {LimitSeconds} seconds, so it was stopped. Build again to a local folder");
                return -1;
            }
            process.WaitForExit(); // Its last lines
            foreach (var line in error.ToString().Split('\n'))
            {
                if (line.Trim().Length > 0) said.Add(line.TrimEnd('\r'));
            }
            return process.ExitCode;
        }
    }

    // What the runtime makes and reads by reflection alone, kept by Unity's linker at any stripping level: the
    // authenticator's class, and the classes its payload is made of, whose fields are sent by name
    sealed class PurrAuthenticatorLink : IUnityLinkerProcessor
    {
        public int callbackOrder => 0;

        public string GenerateAdditionalLinkXmlFile(BuildReport report, UnityLinkerBuildPipelineData data)
        {
            var kind = PurrAuthenticatorBuild.Named();
            if (kind == null) return null;
            var kept = new HashSet<Type>();
            for (var at = kind; at != null && at.FullName?.StartsWith("PurrNet.Cheetah.MatchAuthenticator", StringComparison.Ordinal) == false; at = at.BaseType)
            {
                Keep(at, kept, false);
                if (at.BaseType != null && at.BaseType.IsGenericType)
                    foreach (var argument in at.BaseType.GetGenericArguments()) Keep(argument, kept, true);
            }
            var text = new StringBuilder("<linker>\n");
            foreach (var assembly in kept.GroupBy(t => t.Assembly.GetName().Name))
            {
                text.Append($"  <assembly fullname=\"{assembly.Key}\">\n");
                foreach (var type in assembly) text.Append($"    <type fullname=\"{type.FullName.Replace('+', '/')}\" preserve=\"all\"/>\n");
                text.Append("  </assembly>\n");
            }
            var path = Path.GetFullPath(Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "authenticator.link.xml"));
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            File.WriteAllText(path, text.Append("</linker>\n").ToString());
            return path;
        }

        static void Keep(Type type, HashSet<Type> kept, bool fields)
        {
            if (type.IsGenericParameter) return;
            if (type.HasElementType)
            {
                Keep(type.GetElementType(), kept, fields);
                return;
            }
            if (type.IsGenericType)
            {
                foreach (var argument in type.GetGenericArguments()) Keep(argument, kept, fields);
                type = type.GetGenericTypeDefinition();
            }
            if (type.Assembly == typeof(object).Assembly || type.Namespace == "System" || type.Namespace?.StartsWith("System.", StringComparison.Ordinal) == true) return;
            if (!kept.Add(type) || !fields) return;
            foreach (var field in type.GetFields(BindingFlags.Public | BindingFlags.Instance)) Keep(field.FieldType, kept, true);
        }

#if !UNITY_2021_2_OR_NEWER
        public void OnBeforeRun(BuildReport report, UnityLinkerBuildPipelineData data) { }
        public void OnAfterRun(BuildReport report, UnityLinkerBuildPipelineData data) { }
#endif
    }
}
