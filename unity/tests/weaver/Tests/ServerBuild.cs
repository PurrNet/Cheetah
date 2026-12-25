// Unit tests for dedicated server build argument formatting, output normalization, batch CLI parsing,
// progress detection, and diagnostic classification (Editor/PurrServerBuild.cs), run outside Unity.

using System;
using PurrNet.Cheetah.Editor;

namespace WeaverTests
{
    static class ServerBuild
    {
        public static void Run()
        {
            // ---- DefaultExecutableName ----
            Program.Same(PurrServerBuild.DefaultExecutableName("Arena", true), "Arena-server.exe", "Windows default server name");
            Program.Same(PurrServerBuild.DefaultExecutableName("Arena", false), "Arena-server", "POSIX default server name");
            Program.Same(PurrServerBuild.DefaultExecutableName("My Arena Game", true), "My-Arena-Game-server.exe", "spaces collapse to dashes");
            Program.Same(PurrServerBuild.DefaultExecutableName("   ", false), "game-server", "blank product name falls back to game");
            Program.Same(PurrServerBuild.DefaultExecutableName("Arena...", false), "Arena-server", "trailing dots trimmed");

            // ---- NormalizeOutputPath ----
            Program.Same(PurrServerBuild.NormalizeOutputPath("Builds/Arena-server", true), "Builds/Arena-server.exe", "Windows appends .exe when missing");
            Program.Same(PurrServerBuild.NormalizeOutputPath("Builds/Arena-server.exe", true), "Builds/Arena-server.exe", "Windows keeps existing .exe");
            Program.Same(PurrServerBuild.NormalizeOutputPath("Builds/Arena-server", false), "Builds/Arena-server", "POSIX leaves extensionless path unchanged");
            Program.Same(PurrServerBuild.NormalizeOutputPath("  Builds/Arena-server  ", false), "Builds/Arena-server", "trims whitespace");
            Program.Same(PurrServerBuild.NormalizeOutputPath("", true), null, "empty path rejected");
            Program.Same(PurrServerBuild.NormalizeOutputPath("Builds/\"bad\"", true), null, "quoted path rejected");

            // ---- BuildArguments ----
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server.exe", true),
                "build Assets --assets Assets --server --embedded-clients --release -o \"Builds/Arena-server.exe\"",
                "release server build CLI arguments");
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server.exe", false),
                "build Assets --assets Assets --server --embedded-clients --dev -o \"Builds/Arena-server.exe\"",
                "the server Editor Play joins has what is [Dev], omits --release and never emits --batch");
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server"),
                "build Assets --assets Assets --server --embedded-clients --release -o \"Builds/Arena-server\"",
                "default BuildArguments is release");
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server", true, true),
                "build Assets --assets Assets --server --embedded-clients --release --linux -o \"Builds/Arena-server\"",
                "a Linux server's CLI arguments, from any system");
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server", true, false, 30),
                "build Assets --assets Assets --server --embedded-clients --release --tick-rate 30 -o \"Builds/Arena-server\"",
                "a server at the project's Tick Rate");
            Program.Same(
                PurrServerBuild.BuildArguments("Builds/Arena-server", true, false, 30, 12),
                "build Assets --assets Assets --server --embedded-clients --release --tick-rate 30 --timeout 12 -o \"Builds/Arena-server\"",
                "a server with its runner's Timeout");

            var emptyRejected = false;
            try { PurrServerBuild.BuildArguments("   "); }
            catch (ArgumentException) { emptyRejected = true; }
            Program.Check(emptyRejected, "BuildArguments rejects empty output path");

            // ---- TryParseBatchArguments ----
            Program.Check(
                PurrServerBuild.TryParseBatchArguments(
                    new[] { "-batchmode", "-purr-server-out", "Builds/Arena-server.exe" },
                    out var outPath, out var release, out var linux, out var err),
                "batch args parse release build");
            Program.Same(outPath, "Builds/Arena-server.exe", "batch output path parsed");
            Program.Same(release, true, "batch defaults to release");
            Program.Same(linux, false, "batch defaults to this machine's system");
            Program.Same(err, null, "no error on valid batch args");

            Program.Check(
                PurrServerBuild.TryParseBatchArguments(
                    new[] { "-purr-server-debug", "-purr-server-out", "Builds/Arena-debug" },
                    out outPath, out release, out linux, out err),
                "batch args parse debug flag");
            Program.Same(outPath, "Builds/Arena-debug", "batch debug output path parsed");
            Program.Same(release, false, "batch -purr-server-debug selects debug");
            Program.Same(err, null, "no error on valid debug batch args");

            Program.Check(
                PurrServerBuild.TryParseBatchArguments(
                    new[] { "-purr-server-linux", "-purr-server-out", "Builds/Arena-server" },
                    out outPath, out release, out linux, out err),
                "batch args parse the Linux flag");
            Program.Same(linux, true, "batch -purr-server-linux builds for Linux");
            Program.Same(release, true, "a Linux batch server is a release build too");

            Program.Check(
                !PurrServerBuild.TryParseBatchArguments(new[] { "-batchmode" }, out _, out _, out _, out err),
                "missing -purr-server-out fails cleanly");
            Program.Check(err != null && err.Contains("-purr-server-out"), "missing arg error mentions -purr-server-out");

            Program.Check(
                !PurrServerBuild.TryParseBatchArguments(new[] { "-purr-server-out", "-purr-server-debug" }, out _, out _, out _, out err),
                "-purr-server-out followed by flag fails cleanly");
            Program.Check(err != null && err.Contains("-purr-server-out"), "dangling flag error mentions -purr-server-out");

            Program.Same(PurrServerBuild.MenuPath, "Tools/PurrNet Cheetah/Build Dedicated Server...", "menu path matches Tools/PurrNet Cheetah");
        }
    }
}
