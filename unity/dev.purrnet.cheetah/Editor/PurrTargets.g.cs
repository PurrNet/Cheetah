// Written by tools/targets.mjs from frontends/targets.json: change the list, and run it.
using System;
using System.Linq;

namespace PurrNet.Cheetah.Editor
{
    /// <summary>What purr builds games for, and from which systems: the one list every engine's package has.</summary>
    static class PurrTargets
    {
        static readonly (string system, string cpu, string flag, string from)[] all =
        {
            ("windows", "x86_64", "", "windows"),
            ("linux", "x86_64", "--linux", "windows linux macos"),
            ("macos", "arm64", "", "macos"),
            ("android", "arm64", "--android", "windows linux macos"),
            ("android", "x86_64", "--android", "windows linux macos"),
            ("ios", "arm64", "--ios", "windows linux macos"),
            ("web", "wasm32", "--web", "windows linux macos"),
        };

        /// <summary>Whether a game for `system` (windows, linux, macos, android, ios, web) is built on `here`.</summary>
        public static bool Builds(string system, string here) => all.Any(t => t.system == system && t.from.Split(' ').Contains(here));

        /// <summary>The CPUs a game for `system` is built for: x86_64, arm64 or wasm32.</summary>
        public static string[] Cpus(string system) => all.Where(t => t.system == system).Select(t => t.cpu).ToArray();

        /// <summary>What purr is asked for `system` with: "--linux", or "" where it's the system purr runs on.</summary>
        public static string Flag(string system) => all.FirstOrDefault(t => t.system == system).flag ?? "";
    }
}
