// Maps and sets, in local state, written in C#. Its texts' defaults need C# 10's field initializers (csc.rsp):
// [Default] takes numbers only.

using System.Collections.Generic;
using PurrNet.Cheetah;

[assembly: Settings(title = "Maps and sets")]

[Local]
public struct Main : IScene { }

// The buttons of the engine the game runs in: it sets one when it's pressed, and the view does what it asks.
public struct Pressed
{
    public bool score;
    public bool tag;
    public bool remove;
    public bool clear;
}

// A score as the engine lists it.
public struct Row
{
    public string text;
    public bool tagged;
    public bool selected;
}

[Local]
public struct Board : ISingleton
{
    public Dictionary<string, int> scores;
    public HashSet<string> tagged;
    public string selected = "Amber"; // The engine sets it: "Amber", "Teal" or "Rose"
    public string result = "Choose a name, then change its entry.";
    public Pressed pressed;

    // What the engine shows of the two collections.
    public List<Row> rows;
    public string lookup;
    public string tags;

    public Board() { }
}

public static class Maps
{
    [On<Events.EarlySpawned>, Local, With<Main>]
    static void Setup(Events.EarlySpawned spawned, ref Board board)
    {
        board.scores["Amber"] = 2;
        board.scores["Teal"] = 1;
    }

    [View, Native]
    static void Show(ref Board board)
    {
        // An indexed write adds a missing key; an existing score grows.
        if (board.pressed.score)
        {
            board.scores[board.selected] += 1; // expect: PCS0918
            board.result = $"{board.selected}: score added.";
        }
        // Add returns false when the set already holds the key.
        if (board.pressed.tag)
        {
            var added = board.tagged.Add(board.selected);
            board.result = added ? "Set.Add: true, a new tag." : "Set.Add: false, already tagged.";
        }
        if (board.pressed.remove)
        {
            board.scores.Remove(board.selected);
            board.tagged.Remove(board.selected);
            board.result = $"{board.selected}: score and tag removed.";
        }
        if (board.pressed.clear)
        {
            board.scores.Clear();
            board.tagged.Clear();
            board.result = "Both collections are empty.";
        }
        board.pressed = new Pressed();

        // Scores, in insertion order.
        board.rows.Clear();
        foreach (var entry in board.scores)
        {
            board.rows.Add(new Row
            {
                text = $"{entry.Key}: {entry.Value}",
                tagged = board.tagged.Contains(entry.Key),
                selected = entry.Key == board.selected,
            });
        }

        // One lookup returns both presence and the score, or zero if absent.
        var found = board.scores.TryGetValue(board.selected, out var score);
        board.lookup = $"TryGet: {found}, out score = {score}";
        board.tags = $"Tags: {board.tagged}";
    }
}
