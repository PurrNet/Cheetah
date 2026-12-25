// What a [Worker] and its calls refuse, each with what to write.
using System;
using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

public struct Dug : IEvent { public int x; }
public class Settings { public int size; }
public struct Holds { public Settings settings; }

public static class Shared
{
    public static int calls;
    public static int Next() => ++calls;                                        // expect: PCS0597
}

public partial class Chunk : SimulatedIdentity
{
    public int seed;
    [Local] public int built;

    // What a worker is
    [Worker] PurrTask<int> Own(int x) => x;                                     // expect: PCS0597
    [Worker] static void Gives(int x) { }                                       // expect: PCS0597
    [Worker] static PurrTask Nothing(int x) => default;                         // expect: PCS0597
    [Worker] static int Plain(int x) => x;                                      // expect: PCS0597
    [Worker] static async PurrTask<int> Waits(int x) { await Good(x); return x; } // expect: PCS0597
    [Worker] static PurrTask<T> Any<T>(T x) => x;                               // expect: PCS0597
    [Worker, Simulate] static void Both() { }                                   // expect: PCS0597

    // What it takes and gives
    [Worker] static PurrTask<int> Into(ref int x) => x;                         // expect: PCS0597
    [Worker] static PurrTask<int> Map(Transform map) => 1;                      // expect: PCS0597
    [Worker] static PurrTask<int> Deep(Holds holds) => 1;                       // expect: PCS0597
    [Worker] static PurrTask<int> Calls(Func<int> f) => 1;                      // expect: PCS0597
    [Worker] static PurrTask<Settings> Made(int x) => null;                     // expect: PCS0597
    [Worker] static PurrTask<int> Named(int priority) => priority;              // expect: PCS0597

    // What it reaches
    [Worker] static PurrTask<float> Clock(int x) => UnityEngine.Time.time;      // expect: PCS0597
    [Worker] static PurrTask<float> Rolls(int x) => UnityEngine.Random.value;   // expect: PCS0597
    [Worker] static PurrTask<int> Makes(int x) { new GameObject(); return x; }  // expect: PCS0597
    [Worker] static PurrTask<int> Counts(int x) => Shared.Next();
    [Worker] static PurrTask<int> Spawns(int x) { Match.Spawn(new Chunk()); return x; } // expect: PCS0597
    [Worker] static PurrTask<int> Nests(int x) { var inner = Good(x); return x; } // expect: PCS0597
    [ViewCall] static void Beeps(int x) { }
    [Worker] static PurrTask<int> Calls(int x) { Beeps(x); return x; }          // expect: PCS0597

    [Worker] static PurrTask<int> Good(int x) => x;

    // Where one is started
    [Simulate] void Tick() { var later = Good(seed); }                          // expect: PCS0598
    [On<Dug>] async PurrTask Digs(Dug dug) { seed = await Good(dug.x); }        // expect: PCS0598

    // A view that waits
    [View] async void Shows() { built = await Good(1); }                        // expect: PCS0553
    [View] PurrTask Hands() => default;                                         // expect: PCS0553
    [View] async PurrTask Changes() { seed = await Good(1); }                   // expect: PCS0506
    [View] async PurrTask<int> Gives() => await Good(1);                        // expect: PCS0012

    // [Local] is a field's word, and an [On<T>]'s
    [Local] int Helper() => built;                                              // expect: PCS0026
}

public static class Native
{
    // The simulation's local code keeps a worker's task and cancels it; its priority is its call's
    [On<Dug>, Local] static async PurrTask Keeps(Dug dug) { var task = Other(dug.x); await task.With(WorkerPriority.Urgent); } // expect: PCS0598
    // ...and one that waits is handed no rows, which change while it does
    [View, Native] static async PurrTask Rows(Query<DugRow> rows) { int n = 0; foreach (var row in rows) n += row.dirt.depth; await Other(n); } // expect: PCS0598
    [Worker] static PurrTask<int> Other(int x) => x;
}

public struct Dirt : IComponent { public int depth; }
public struct DugRow : IRow { public Entity entity; public Dirt dirt; }
