// What a static [View] refuses (PCS0553): plain C# Unity's runner calls once a frame, or for each entity that has what
// it names, as a static [Simulate] is. It changes nothing of the match, and what plain C# isn't handed yet is said with
// the [Native] form, which the simulation compiles.
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Tally : ISingleton { public int count; }
public struct Score : ISingleton { public int points; [Local] public int shown; }
public struct Glint : IComponent { public float at; }

public static class Board
{
    [View] static void Shows(in Tally tally) => Camera.main.fieldOfView = 60 + tally.count;    // plain C#: allowed
    [View] static void Each(in Spark spark) => Camera.main.fieldOfView = spark.heat;          // each entity with a Spark
    [View] static void One(Target target, Entity self) { }                                    // each Target's object
    [View, With<Spark>] static void Filtered(in Tally tally, Entity self) { }          // each entity with a Spark
    [View] static void Counts(ref Score score) => score.shown++;                              // a [Local] field written back
    [View] static void Reads() { foreach (var spark in FindAll<Spark>()) Camera.main.fieldOfView = spark.heat; } // a component struct's rows

    [View] static void Writes(ref Tally tally) { }                          // expect: PCS0553
    [View] static void Scores(ref Score score) => score.points++;           // expect: PCS0553
    [View] static void Gives(out Tally tally) { tally = default; }          // expect: PCS0553
    [View] static void Holds([Verified] ref Score score) { }                // expect: PCS0553
    [View] static void Confirms([Verified] Target target) { }               // expect: PCS0553
    [View] static void Names(Entity self) { }                               // expect: PCS0553
    [View, With<Glint>(Local = true)] static void Lit() { }         // expect: PCS0553
    [View] static int Returns(in Tally tally) => tally.count;               // expect: PCS0012
    [View] static void Pokes() => Send(new Poke { strength = 1 });          // expect: PCS0553
    [View] static void Goes() { foreach (var each in FindAll<Target>()) each.shown = 1; } // expect: PCS0553

    // Views that wait on each other have no order
    [View, After(nameof(Second))] static void First(in Tally tally) { }   // expect: PCS0519
    [View, Native, After(nameof(First))] static void Second() { }
}
