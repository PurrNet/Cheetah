// What a Unity developer fills in the Inspector as arrays, tags as Unity saves them, and statics, in the simulation.
// The two prefabs and the scene are made by Assets/Editor/MarketSetup.cs, through Unity's own API, and played by
// Assets/Tests/Play/MarketTests.cs, where plain C# reads it all back. Stall.cs is what the market makes, and Board.cs
// the plain script that reads the market as a HUD would.

using System;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A row of the Inspector's list: a plain class of the game's own data, with a prefab and an array of its own
    [Serializable]
    public class Offer
    {
        public int cost;
        public float weight;
        public Stall prefab;
        public int[] sizes;
    }

    // What the match comes to: the market's day, once it's closed
    public struct Takings
    {
        public PlayerID closer;
        public int sold;
        public List<int> sales;
        public string said;
    }

    // Makes a stall every ten ticks, three in all, from the prefabs its arrays name
    public class Market : SimulatedIdentity
    {
        public static Market Instance;      // Plain C#'s own: set in Awake below, which the simulation doesn't run
        public static int Sold;             // The simulation changes it: the match's, one value for every machine
        public static Stall Newest;         // The stall the simulation last made: the match's too, a reference
        public static readonly List<int> Sales = new List<int>(); // ...and each price it sold at, in order
        public static int Stalls;           // How many it made: no plain code of this assembly reads it (the tests' does)

        [MatchResult] public static Takings takings; // The match's result: plain C# reads it once the match is over too

        public int[] prices;                // 3, 5 and 8 in the Inspector
        public float[] weights;             // 0.5 and 1.5
        public string[] signs;              // "north" and an empty one
        public Offer[] offers;              // Two rows, each with a prefab and sizes of its own
        public Stall[] stallPrefabs;        // An array of prefabs: what Instantiate below is handed
        public Stall[] placed;              // Objects of the scene
        public int[] emptied = { 1, 2 };    // Emptied in the Inspector: empty in the match, whatever is declared here
        [SerializeField] int[] hidden;      // A private array Unity saves: 42

        public int ticks;
        public int total;                   // The prices' sum
        public float heaviest;              // The weights' largest
        public int letters;                 // The signs' lengths, and one for each sign
        public int offered;                 // The offers' costs and sizes
        public int kept;                    // What `emptied` and `hidden` hold
        public int stocked;                 // The placed stalls' stock, read through the array
        public int made;
        public int found = -1;              // The number of the first stall with the tag "Finish", or -1
        [Local] public int shown;           // `Sold` as this frame has it, for plain C# (Show)
        [Local] public bool pressed;        // Whether this machine's Space key is held this frame (Show)

        void Awake() => Instance = this;

        [Simulate]
        void Run()
        {
            ticks += 1;
            total = 0;
            foreach (int price in prices) total += price;
            heaviest = 0;
            for (int i = 0; i < weights.Length; i++) heaviest = Mathf.Max(heaviest, weights[i]);
            letters = signs.Length;
            foreach (string sign in signs) letters += sign.Length;
            offered = 0;
            foreach (Offer offer in offers)
            {
                offered += offer.cost;
                foreach (int size in offer.sizes) offered += size;
            }
            kept = emptied.Length * 1000;
            foreach (int one in hidden) kept += one;
            stocked = 0;
            foreach (Stall stall in placed) stocked += stall.stock;

            var closed = GameObject.FindWithTag("Finish");
            found = closed != null ? closed.GetComponent<Stall>().number : -1;

            if (ticks % 10 != 0 || made >= 3) return;
            // The first from the array of prefabs, the second from a row of the offers, the third from the array again
            Stall prefab = made == 1 ? offers[1].prefab : stallPrefabs[made / 2];
            var next = Instantiate(prefab, new Vector3(made * 2, 0, 9), Quaternion.identity);
            next.number = made + 1;
            // The price is taken into a local first: an amount read from an array in the statement that adds it
            // to a static keeps the method on one thread (the hint PCS0931 says so where it does)
            int sale = prices[made];
            made += 1;
            Sold += sale;
            Newest = next;
            Sales.Add(sale);
            Stalls = made;
        }

        // The match's last tick: what it changes after the line that finishes it is in the result
        [Command]
        public void Close([Sender] PlayerID sender = default)
        {
            foreach (int sale in Sales) takings.sales.Add(sale);
            Match.Finish();
            takings.closer = sender;
            takings.sold = Sold;
            takings.said = "closed";
        }

        // Each frame, on this machine: a copy of the static in a [Local] field (plain C# reads `Sold` itself too, as
        // the Board does: nothing has to be written for that), and Unity's `Input`, which in the simulation's code is
        // this machine's devices as the frame has them
        [View]
        void Show()
        {
            shown = Sold;
            pressed = Input.GetKey(KeyCode.Space);
        }
    }
}
