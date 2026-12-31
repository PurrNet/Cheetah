// A simulated class's statics. The ones the simulation's code uses are the match's (the facts beside this file say
// which, as the lowering would: Weaver.Statics.identities.json), and plain C# reads the C# static itself: the
// post-processor writes the fill that stores the match's value into each, and Statics.cs in Tests runs it.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Kept
{
    public enum Mood : byte { Calm, Angry, Asleep }

    public struct Rate
    {
        public int percent;
        public float bonus;
    }

    public class Guard : SimulatedIdentity
    {
        public int post;
    }

    public class Bank : SimulatedIdentity
    {
        // The match's, each of a kind plain C# can be shown
        public static int Money = 100;
        public static float Interest { get; private set; }
        public static string Motto;
        public static Mood Climate;
        public static Vector3 Vault;
        public static Bank Main;
        public static Rate Rates;
        public static readonly List<int> Ledger = new List<int>();
        public static List<Guard> Guards; public static List<Rate> Tiers; // ...and a list of the game's own structs
        // ...read by plain code through a property with code alone
        public static int Fee;
        // This machine's, kept beside the match's
        [Local] public static int Flash;
        // The match's, read by the simulation's code alone in this assembly: another assembly's plain code reads it
        public static int Unread;
        // ...and by nobody's plain code
        public static int Silent;
        // The match's, of a kind plain C# can't be shown
        public static List<System.Action> Odds = new List<System.Action>();
        // Plain C#'s own: set by an Awake Unity runs, which the facts mark, and never stored
        public static Bank Instance;
        // No static of the match: the simulation's code doesn't use it, and the facts don't say it
        public static int Mine = 3;

        public int deposits;

        [Simulate]
        void Tick()
        {
            deposits += Money + Unread + Silent;
        }

        void Awake()
        {
            Instance = this;
        }

        void Update()
        {
            Mine = Money > 0 ? 1 : 0;
        }

        // A static property with code: plain C# may call it, and what it reads is read by plain C#
        public static float Yield => Money * Interest + Fee;
    }

    // A class whose kept static no plain code of its own assembly reads: it is filled all the same where another
    // assembly's code reads it, and nothing is asked of the match where none does
    public class Mint : SimulatedIdentity
    {
        public static int Coins;

        public int struck;

        [Simulate]
        void Strike()
        {
            struck = ++Coins;
        }
    }

    // A plain script of the class's own assembly, reading each as a HUD does
    public class Teller : MonoBehaviour
    {
        public int money, percent, entries, flash, mine;
        public float interest, bonus, gain;
        public string motto;
        public Mood climate;
        public Vector3 vault;
        public Bank main, instance;
        public List<Guard> guards; public List<Rate> tiers;

        void Update()
        {
            money = Bank.Money;
            interest = Bank.Interest;
            motto = Bank.Motto;
            climate = Bank.Climate;
            vault = Bank.Vault;
            main = Bank.Main;
            percent = Bank.Rates.percent;
            bonus = Bank.Rates.bonus;
            entries = Bank.Ledger.Count;
            guards = Bank.Guards; tiers = Bank.Tiers;
            flash = Bank.Flash;
            mine = Bank.Mine;
            instance = Bank.Instance;
            gain = Bank.Yield;
        }

        // What plain C# isn't shown: said here, once
        public int Lacking() => Bank.Odds.Count + Bank.Odds.Count;
    }
}
