using System.Collections.Generic;
using UnityEngine;

public static class Scoring
{
    public static void Add(List<int> to, int score) => to.Add(score);
    public static int Best(List<int> of) => of.Count > 0 ? of[0] : 0;
    public static void Zero(ref int floors) => floors = 0;
}

// Plain C# that hands a simulated object's state to a method that changes it, by its name and by a
// `ref` local's, which is refused where the local is made
public class Board : MonoBehaviour
{
    public Tower tower;
    readonly List<int> shown = new List<int>();

    void Update()
    {
        Scoring.Add(shown, Scoring.Best(tower.scores));
        Scoring.Add(tower.scores, 1); // expect: PCS0506
    }

    void LateUpdate()
    {
        ref var kept = ref tower.scores; // expect: PCS0506
        Scoring.Add(kept, 2);
        ref int height = ref tower.floors; // expect: PCS0506
        height = 3;
        Scoring.Zero(ref height);
    }
}
