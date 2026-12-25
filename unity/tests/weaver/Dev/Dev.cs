// What is [Dev], of simulated classes and plain ones, beside what every build has: a release's compile is woven with
// none of it (IdentityWeaver.Dev.cs). Weaver.Dev.identities.json beside it is what the lowering would have written.

using System;
using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;

namespace DevGame
{
    public static class Seen
    {
        public static int Kept, Dev;
        public static string Said;
    }

    public struct Hit : IEvent
    {
        public int amount;
    }

    public class Gun : SimulatedIdentity
    {
        public int ammo;

        [Command] public void Reload(int count) { ammo += count; }
        [Dev, Command] public void GiveAmmo(int count) { Seen.Said = "cheat: ammo"; ammo += count; }
        [Dev, Simulate] void Refill() { Seen.Said = "cheat: refill"; ammo = 5; }
        [View] void Show() { Seen.Kept += ammo; }
        [On<Hit>, With<Gun>] void Struck(Hit hit) { ammo -= hit.amount; }
        [Dev, View] void DrawAmmo() { Seen.Said = "cheat: view"; Seen.Dev += ammo; }
        [Dev, On<Hit>, Local] void Heard(Hit hit) { Seen.Said = "cheat: heard"; Seen.Dev += hit.amount; }
    }

    [Dev]
    public class GunRange : SimulatedIdentity
    {
        public int targets = 3;

        [Simulate] void SetUp() { Seen.Said = "cheat: range"; targets = 3; }
        [View] void Draw() { Seen.Said = "cheat: draw"; Seen.Dev += targets; }
    }

    // Plain C#: a HUD's own cheats
    public class Hud
    {
        public int Count(int by) { Func<int, int> add = v => v + by; return add(1); }

        [Dev] public int Count() { Seen.Said = "cheat: count"; Func<int, int> add = v => { Seen.Said = "cheat: lambda"; return v + 1; }; return add(1) + Inner(); int Inner() { Seen.Said = "cheat: local"; return 4; } }
        [Dev] public IEnumerator Flash() { Seen.Said = "cheat: flash"; yield return null; Seen.Dev++; }
        public IEnumerator Blink() { yield return null; Seen.Kept++; }
        [Dev] public Dictionary<string, int> Table() => new Dictionary<string, int> { { "cheat: table", 1 } };
        [Dev] public DateTime When() => new DateTime(2000, 1, 1);
        [Dev] public T Same<T>(T value) => value;
        [Dev] public void Try() { try { Seen.Said = "cheat: try"; } finally { Seen.Dev++; } }
    }

    [Dev]
    public class Tools
    {
        public int Open { get; set; } = 2;
        public int Doubled => Open * 2;
        public void Run() { Seen.Said = "cheat: tools"; Seen.Dev++; }

        public class Inner { public void Run() { Seen.Said = "cheat: inner"; } }
    }
}
