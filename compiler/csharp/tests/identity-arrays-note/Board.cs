using System;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Board : SimulatedIdentity
{
    public Mark[] marks = new Mark[3];            // List<Mark> marks = [default, default, default];
    public int[] scores;
    public int[] best;
    public int total;

    // system (mut Board board): across threads
    [Simulate]
    public void OnTick()
    {
        marks[0].Hit();                           // the array's own element: taken out, Hit, put back
        marks[1].hits += 2;                       // board.marks[1].hits += 2;   a number is changed where it is
        marks[2].label = "last";                  // text: taken out and put back
        if (scores.Length < marks.Length)
            scores = new int[marks.Length];       // the list emptied and made that long
        Add(ref scores, marks[0].hits);           // Add(board.scores, board.marks[0].hits);
        Array.Resize(ref best, 2);                // board.best.Resize(2);
        best[0] = Mathf.Max(best[0], Total(scores));
        int[] weights = { 3, 2, 1 };              // int[3] weights = [3, 2, 1];   only read by index: a fixed array
        total = Total(scores) * weights[0];
        int[] top = (int[])scores.Clone();        // mut List<int> top = board.scores;   a copy
        top[0] = 0;
        total += Total(top) + Blank(2).Length;
    }

    static void Add(ref int[] values, int by)     // void Add(mut List<int> values, int by)
    {
        for (int i = 0; i < values.Length; i++)
            values[i] += by;
    }

    static int Total(int[] values)                // int Total(List<int> values)
    {
        int sum = 0;
        foreach (int value in values)
            sum += value;
        return sum;
    }

    static int[] Blank(int count) => new int[count];
}
