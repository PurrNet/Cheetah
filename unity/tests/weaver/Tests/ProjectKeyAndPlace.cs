// Unit tests for standalone PurrRunner PurrLay project key resolution (Runtime/PurrProjectKey.cs)
// and host migration place encoding (Runtime/Transports/PurrMigrationPlace.cs), run outside Unity.

using System;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Unity
{
    // Minimal stand-ins for PurrBuilt and PurrRunner statics read by PurrProjectKey.cs outside Unity.
    internal static class PurrBuilt
    {
        internal static string ProjectKey;
    }

    internal static class PurrRunner
    {
        internal static Func<string> FindProjectKey;
    }
}

namespace WeaverTests
{
    static class ProjectKeyAndPlace
    {
        // Stand-ins exercising PurrProjectKey's reflection probe without a PurrServices dependency.
        sealed class PurrServices
        {
            public static string ProjectKey { get; set; }
            public static string BuildProjectKey { get; set; }
        }

        sealed class PurrServicesConfig
        {
            public static PurrServicesConfig Instance { get; set; }
            public string PublicKey { get; set; }
        }

        sealed class ApplicationConstants
        {
            public static string Value;
            public static string BuildValue;

            public static bool TryGet(string key, out string value)
            {
                if (key == "PURRSERVICES_PROJECT_KEY" && Value != null)
                {
                    value = Value;
                    return true;
                }
                if (key == "PURRSERVICES_BUILD_PROJECT_KEY" && BuildValue != null)
                {
                    value = BuildValue;
                    return true;
                }
                value = null;
                return false;
            }
        }

        // PurrNet's own read of the link, and the constant it's kept under, as PurrNet 1.27 has them
        static class PurrServicesProjectLink
        {
            public static string projectKey => "pk_link";
            public static string buildProjectKey => "pk_link_build";
        }

        static class Kept
        {
            public sealed class ApplicationConstants
            {
                public static bool TryGet(string key, out string value)
                {
                    value = key == "PurrServices.build.apiKey" ? "pk_kept" : null;
                    return value != null;
                }
            }
        }

        public static void Run()
        {
            // ---- PurrProjectKey.Clean ----
            Program.Same(PurrProjectKey.Clean("  pk_live_123  "), "pk_live_123", "projectKey trims surrounding whitespace");
            Program.Same(PurrProjectKey.Clean(""), null, "empty projectKey is null");
            Program.Same(PurrProjectKey.Clean("   "), null, "whitespace-only projectKey is null");
            Program.Same(PurrProjectKey.Clean("has space"), null, "projectKey with interior whitespace is rejected");
            Program.Same(PurrProjectKey.Clean("line\r\nheader"), null, "projectKey with CR/LF is rejected (header-safe)");
            Program.Same(PurrProjectKey.Clean(new string('a', 127)), new string('a', 127), "127-byte key fits purrlay.c's 128-byte buffer");
            Program.Same(PurrProjectKey.Clean(new string('a', 128)), null, "128-byte key is rejected");

            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(PurrServicesProjectLink) }, forBuild: false), "pk_link",
                "the project PurrNet says is linked");
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(PurrServicesProjectLink) }, forBuild: true), "pk_link_build",
                "...and the one its player builds have");
            foreach (var forBuild in new[] { false, true })
            {
                Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(Kept.ApplicationConstants) }, forBuild), "pk_kept",
                    "the link PurrServices keeps, with no PurrNet to read it");
            }

            // ---- PurrProjectKey.Resolve precedence ----
            PurrBuilt.ProjectKey = null;
            PurrRunner.FindProjectKey = null;
            PurrProjectKey.ResetCache();

            Program.Same(PurrProjectKey.Resolve("  pk_explicit  ", "pk_built", () => "pk_setting"), "pk_explicit",
                "explicit PurrRunner.projectKey wins over PurrBuilt and Project Settings");
            Program.Same(PurrProjectKey.Resolve("", "pk_built", () => "pk_setting"), "pk_built",
                "PurrBuilt.ProjectKey wins over Project Settings when explicit key is empty");
            Program.Same(PurrProjectKey.Resolve("", "", () => "  pk_setting  "), "pk_setting",
                "Project Settings wins when explicit and PurrBuilt keys are empty");

            PurrBuilt.ProjectKey = "pk_static_built";
            PurrRunner.FindProjectKey = () => "pk_static_setting";
            Program.Same(PurrProjectKey.Resolve(null), "pk_static_built", "static PurrBuilt.ProjectKey is read by default");
            PurrBuilt.ProjectKey = "";
            Program.Same(PurrProjectKey.Resolve(null), "pk_static_setting", "static PurrRunner.FindProjectKey is read when PurrBuilt has no key");
            PurrRunner.FindProjectKey = null;
            Program.Same(PurrProjectKey.Resolve(null), null, "null when nothing sets a key");
            Program.Same(PurrProjectKey.ResolveForBuild("  pk_proj_build  "), "pk_proj_build", "ResolveForBuild uses explicit Project Settings key when set");
            Program.Same(PurrProjectKey.ResolveForBuild(""), null, "ResolveForBuild returns null when no setting or PurrServices key is present");

            // ---- PurrProjectKey reflection over PurrServices / ApplicationConstants stand-ins ----
            PurrServices.ProjectKey = "pk_svc_editor";
            PurrServices.BuildProjectKey = "pk_svc_build";
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(PurrServices) }, forBuild: false), "pk_svc_editor",
                "reflection finds static PurrServices.ProjectKey");
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(PurrServices) }, forBuild: true), "pk_svc_build",
                "build reflection prefers PurrServices.BuildProjectKey");

            PurrServices.ProjectKey = null;
            PurrServices.BuildProjectKey = null;
            PurrServicesConfig.Instance = new PurrServicesConfig { PublicKey = "pk_cfg_instance" };
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(PurrServicesConfig) }, forBuild: false), "pk_cfg_instance",
                "reflection finds singleton PurrServicesConfig.Instance.PublicKey");
            PurrServicesConfig.Instance = null;

            ApplicationConstants.Value = "pk_app_const";
            ApplicationConstants.BuildValue = "pk_app_build";
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(ApplicationConstants) }, forBuild: false), "pk_app_const",
                "reflection reads PurrNet ApplicationConstants.TryGet");
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(ApplicationConstants) }, forBuild: true), "pk_app_build",
                "build reflection prefers build key in ApplicationConstants.TryGet");
            ApplicationConstants.Value = "invalid with spaces";
            Program.Same(PurrProjectKey.ResolveFromTypes(new[] { typeof(ApplicationConstants) }, forBuild: false), null,
                "reflection ignores non-header-safe strings");
            ApplicationConstants.Value = null;
            ApplicationConstants.BuildValue = null;

            // ---- PurrMigrationPlace round-trip ----
            Program.Same(PurrMigrationPlace.Place("192.168.1.5", 7777), "41e61c0a80105", "IPv4 + port encodes to 13 alphanumeric chars");
            Program.Check(PurrMigrationPlace.Placed("41e61c0a80105", out var addr, out var port) && addr == "192.168.1.5" && port == 7777,
                "IPv4 + port decodes back");
            Program.Same(PurrMigrationPlace.Place("::ffff:127.0.0.1", 5000), "413887f000001", "IPv4-mapped IPv6 encodes as IPv4");
            Program.Same(PurrMigrationPlace.Place("fe80::1", 5000), null, "IPv6 address returns null");
            Program.Same(PurrMigrationPlace.Place("76561198000000000", 7777), "n1e6176561198000000000", "alphanumeric peer ID encodes");
            Program.Check(PurrMigrationPlace.Placed("n1e6176561198000000000", out addr, out port) && addr == "76561198000000000" && port == 7777,
                "alphanumeric peer ID decodes back");
            Program.Check(PurrMigrationPlace.Placed("r", out addr, out port) && addr == null && port == 0,
                "PurrTransport relay room token 'r' decodes");
            Program.Check(!PurrMigrationPlace.Placed("", out _, out _) && !PurrMigrationPlace.Placed("x", out _, out _)
                && !PurrMigrationPlace.Placed("41e61c0a8010z", out _, out _), "malformed places are refused");
        }
    }
}
