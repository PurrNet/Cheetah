// Unity's script on and off as the simulation has it. A script the simulation turned
// off has its class's tag in the match, `Mover_Disabled`, which only a class whose `enabled` the simulated code reads or
// writes has. Its MonoBehaviour's `enabled` is then what the match has, so Unity runs its OnEnable, its Update and its
// [View] methods as it does any script's. Nothing is looked at in a frame with the last one's entities and the same
// ones off, and a game with no such tag pays one test a frame.

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        // A class whose scripts the simulation turns off, and those under it
        sealed class Switched
        {
            internal Type Class;
            internal int Tag;                // `Mover_Disabled`
            internal int Shown = -1;         // The runner's ShownSerial, as it was last gone through
            internal byte[] Rows = Array.Empty<byte>();
            internal int RowsSize = -1;
            internal List<SimulatedIdentity> Off = new List<SimulatedIdentity>(), Was = new List<SimulatedIdentity>();
        }

        static Switched[] switched = Array.Empty<Switched>();
        // Those told their entity since the last pass: each is as its own entity has it, whatever its object was saved
        // with or showed before
        static readonly List<SimulatedIdentity> toldNow = new List<SimulatedIdentity>();
        static int offRound;

        static void FindSwitched(PurrRunner runner)
        {
            toldNow.Clear();
            List<Switched> all = null;
            foreach (var c in IdentityWeave.All)
            {
                var tag = runner.schema?.TypeIndex(c.Component + "_Disabled") ?? -1;
                if (tag < 0) continue;
                runner.Want(c.Component + "_Disabled");
                (all ??= new List<Switched>()).Add(new Switched { Class = c.Type, Tag = tag });
            }
            switched = all?.ToArray() ?? Array.Empty<Switched>();
            if (switched.Length == 0) return;
            foreach (var view in runner.Views)
            {
                if (view == null || view.entity.local || !(view.Identities is SimulatedIdentity[] beside)) continue;
                foreach (var one in beside) ToldSwitched(one);
            }
        }

        static void StopSwitched()
        {
            switched = Array.Empty<Switched>();
            toldNow.Clear();
        }

        static void ToldSwitched(SimulatedIdentity one)
        {
            foreach (var s in switched)
            {
                if (s.Class.IsInstanceOfType(one)) toldNow.Add(one);
            }
        }

        static void Switch(PurrRunner runner)
        {
            if (switched.Length == 0) return;
            foreach (var s in switched)
            {
                if (!runner.InPacket(s.Tag)) return; // Asked for since the packet in hand was written: the next has it
            }
            var changed = toldNow.Count > 0;
            foreach (var s in switched)
            {
                var n = runner.packet.Rows((uint)s.Tag, out _, out var entities, out _);
                var still = s.Shown == runner.ShownSerial;
                s.Shown = runner.ShownSerial;
                if (Kept(ref s.Rows, ref s.RowsSize, (byte*)entities, (long)n * 4) && still) continue;
                changed = true;
                (s.Off, s.Was) = (s.Was, s.Off);
                s.Off.Clear();
                var count = System.Math.Min(runner.ShownCount, runner.packet.EntityCount);
                for (var r = 0; r < n; r++)
                {
                    var view = entities[r] < (uint)count ? runner.ByRow[entities[r]] : null;
                    if (view != null && view.GetComponent(s.Class) is SimulatedIdentity one) s.Off.Add(one);
                }
            }
            if (!changed) return;
            // Each is marked before any is turned: the game's own code runs as they are
            offRound++;
            foreach (var s in switched)
            {
                foreach (var one in s.Off) one.offRound = offRound;
            }
            foreach (var s in switched)
            {
                for (var i = 0; i < s.Off.Count; i++) Turn(s.Off[i], false);
                for (var i = 0; i < s.Was.Count; i++)
                {
                    if (s.Was[i].offRound != offRound) Turn(s.Was[i], true);
                }
                s.Was.Clear();
            }
            for (var i = 0; i < toldNow.Count; i++)
            {
                if (toldNow[i].offRound != offRound) Turn(toldNow[i], true);
            }
            toldNow.Clear();
        }

        static void Turn(SimulatedIdentity one, bool on)
        {
            one.off = !on;
            // Destroyed, or showing no entity: the next it shows says how it is
            if (one == null || one.view == null || one.lost || one.enabled == on) return;
            one.enabled = on;
        }
    }
}
