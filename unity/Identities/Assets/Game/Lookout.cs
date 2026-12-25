using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Plain C# beside the Scout, as a game's view code is: what its Update read of the simulation's references, struct
    // and lists, what it asked of entities by their handles, and the [Local] fields it writes and reads back, kept
    // for the tests and the match record to read. It is the game assembly's own plain code, so what it reads is in
    // the Scout's own fill; the tests' assembly reads the same fields as another assembly does.
    public class Lookout : MonoBehaviour
    {
        public int updates;

        // The simulation's fields, as Update read them
        public Launcher watched;
        public Health nobody;
        [System.NonSerialized] public Sighting last; // Read each frame, and nothing Unity saves
        public int counted, countSum;
        public int known;
        public Launcher firstKnown;
        public int ticks;
        public int answered;
        public float shownFor;
        public int hailedBack;

        // What the scout's entity and the launcher's answered
        public bool hasBadge, gotBadge, hasHealth;
        public int rank, triedRank;
        public Launcher launcherOfEntity;
        public Scout scoutOfLauncher;
        public bool launcherHasLauncher;

        Scout scout;

        void Awake()
        {
            scout = GetComponent<Scout>();
        }

        void Update()
        {
            updates++;
            watched = scout.watched;
            nobody = scout.nobody;
            last = scout.last;
            ticks = scout.ticks;
            var counts = scout.counts;
            counted = counts.Count;
            countSum = 0;
            for (var i = 0; i < counts.Count; i++) countSum += counts[i];
            known = scout.known.Count;
            firstKnown = known > 0 ? scout.known[0] : null;
            answered = scout.answered;
            shownFor = scout.shownFor;
            hailedBack = scout.hailedBack;

            // An Entity's own questions, in plain C#: answered from the frame
            var self = scout.entity;
            hasBadge = self.HasComponent<Badge>();
            rank = self.GetComponent<Badge>().rank;
            gotBadge = self.TryGetComponent<Badge>(out var badge);
            triedRank = badge.rank;
            hasHealth = self.HasComponent<Health>();
            var theirs = watched != null ? watched.entity : default;
            launcherOfEntity = theirs.GetComponent<Launcher>();
            launcherHasLauncher = theirs.HasComponent<Launcher>();
            scoutOfLauncher = theirs.GetComponent<Scout>();
        }

        // What a button would call: this machine's own values, the first of which the simulation's view reads
        public void Ask(int what) => scout.asked = what;

        public void Keep(int what) => scout.mine = what;

        // ...and one only a view written as Purr reads (Hails.purr)
        public void Hail(int what) => scout.hailed = what;

        public int Kept => scout.mine;
    }
}
