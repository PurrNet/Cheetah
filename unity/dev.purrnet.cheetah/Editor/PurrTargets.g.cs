// Written by tools/targets.mjs from frontends/targets.json: change the list, and run it.
using System;
using System.Linq;

namespace PurrNet.Cheetah.Editor
{
    /// <summary>What purr builds games for, and from which systems: the one list every engine's package has.</summary>
    static class PurrTargets
    {
        static readonly (string system, string cpus, string flag, string from)[] all =
        {
            ("windows", "x86_64", "", "windows"),
            ("linux", "x86_64", "--linux", "windows linux macos"),
            ("macos", "universal arm64 x86_64", "", "macos"),
            ("android", "arm64", "--android", "windows linux macos"),
            ("android", "x86_64", "--android", "windows linux macos"),
            ("ios", "arm64", "--ios", "windows linux macos"),
            ("web", "wasm32", "--web", "windows linux macos"),
        };

        /// <summary>Whether a game for `system` (windows, linux, macos, android, ios, web) is built on `here`.</summary>
        public static bool Builds(string system, string here) => all.Any(t => t.system == system && t.from.Split(' ').Contains(here));

        /// <summary>The CPUs a player for `system` can be for: x86_64, arm64, universal (a Mac's both) or wasm32.</summary>
        public static string[] Cpus(string system) => all.Where(t => t.system == system).SelectMany(t => t.cpus.Split(' ')).ToArray();

        /// <summary>What purr is asked for `system` with: "--linux", or "" where it's the system purr runs on.</summary>
        public static string Flag(string system) => all.FirstOrDefault(t => t.system == system).flag ?? "";
    }
}
