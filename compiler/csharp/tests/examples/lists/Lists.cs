// A list in local state: sorted, shuffled, grown and emptied. Written in C#.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Math = PurrNet.Cheetah.Math;
using Random = PurrNet.Cheetah.Builtins.Random;

[assembly: Settings(title = "Lists")]

[Local]
public struct Main : IScene { }

// The buttons of the engine the game runs in: it sets one when it's pressed, and the view does what it asks.
public struct Pressed
{
    public bool sortUp;
    public bool sortDown;
    public bool shuffle;
    public bool add;
    public bool insertFirst;
    public bool removeLast;
    public bool clear;
}

[Local]
public struct Bars : ISingleton
{
    [Default(5, 9, 2, 7, 12, 4, 10, 1, 8, 3, 11, 6)] public List<int> heights;
    public Random random;
    public Pressed pressed;

    // What the engine shows beside the bars: the tallest, to scale them by, and the list as text.
    public int tallest;
    public string summary;
}

public static class ListsExample
{
    [View, Native]
    static void Show(ref Bars bars)
    {
        var count = bars.heights.Count;
        var tallest = 1;
        for (var i = 0; i < count; i++) tallest = Math.Max(tallest, bars.heights[i]);
        bars.tallest = tallest;
        bars.summary = $"{count} items: {bars.heights}";

        var order = 0;
        if (bars.pressed.sortUp) order = 1;
        if (bars.pressed.sortDown) order = -1;
        if (bars.pressed.shuffle)
        {
            for (var i = count - 1; i > 0; i--)
            {
                var other = bars.random.NextInt(i + 1);
                var height = bars.heights[i];
                bars.heights[i] = bars.heights[other];
                bars.heights[other] = height;
            }
        }
        if (bars.pressed.add) bars.heights.Add(bars.random.NextInt(1, 13));
        if (bars.pressed.insertFirst) bars.heights.Insert(0, bars.random.NextInt(1, 13));
        if (bars.pressed.removeLast) bars.heights.RemoveAt(count - 1);
        if (bars.pressed.clear) bars.heights.Clear();
        bars.pressed = new Pressed();

        // The comparison says whether the first of two goes before the second: negative when it does.
        if (order > 0) bars.heights.Sort((a, b) => a.CompareTo(b));
        if (order < 0) bars.heights.Sort((a, b) => b.CompareTo(a));
    }
}
