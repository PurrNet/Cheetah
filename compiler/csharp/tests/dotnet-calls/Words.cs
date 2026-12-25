using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public enum Suit { Clubs, Hearts, Spades }

// C#'s own methods of text, each text it makes kept as a number
public class Words : SimulatedIdentity
{
    public int ticks;
    public int joined, joinedOf, joinedMixed, joinedChain, joinedKept, joinedNone, joinedLetters, concat;
    public int padded, paddedWide, inserted, removed, trimmed, trimmedOf, repeated, made, characters;
    public int last, lastText, lastNone, from, fromNone;
    public bool same, sameNot, alike, has, starts, ends, among;
    public int at;
    public int splitFull, splitAny, splitSpaces, splitText, pieces;
    public int middle, tail, head, ends2, part, whole;
    readonly List<string> names = new List<string> { "ada", "bo", "", "cy" };
    readonly List<int> scores = new List<int>();
    readonly Queue<string> line = new Queue<string>();
    readonly HashSet<int> seen = new HashSet<int>();
    readonly int[] costs = { 5, 6, 7, 8, 9 };

    static int Hash(string text)
    {
        int hash = text.Length;
        foreach (char c in text) hash = (hash * 31 + c) % 1000003;
        return hash;
    }

    static int Hash(List<string> texts)
    {
        int hash = texts.Count;
        foreach (var t in texts) hash = (hash * 37 + Hash(t)) % 1000003;
        return hash;
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (scores.Count < 5) scores.Add(ticks * 7 % 5);
        if (line.Count < 3) line.Enqueue("n" + ticks);
        if (seen.Count < 4) seen.Add(ticks);
        string text = $"Round {ticks} of Many";

        joined = Hash(string.Join(", ", names));
        joinedOf = Hash(string.Join('-', scores));
        joinedMixed = Hash(string.Join("/", ticks, "a", Suit.Hearts, 'c'));
        joinedChain = Hash(string.Join(";", scores.Where(s => s > 1).Select(s => s * 2)));
        joinedKept = Hash(string.Join(" ", line)) + Hash(string.Join("+", seen)) + Hash(string.Join("|", costs));
        joinedNone = Hash(string.Join(",", new List<string>()));
        joinedLetters = Hash(string.Join(".", names.Select(n => n.ToUpper())));
        concat = Hash(string.Concat("a", ticks, "b")) + Hash(string.Concat(names));

        padded = Hash(ticks.ToString().PadLeft(5, '0'));
        paddedWide = Hash(("n" + ticks).PadRight(4) + "|" + "wider".PadLeft(3));
        inserted = Hash(text.Insert(5, "<>")) + Hash(text.Insert(0, "^")) + Hash(text.Insert(text.Length, "$"));
        removed = Hash(text.Remove(6)) + Hash(text.Remove(2, 3));
        trimmed = Hash(("  " + text + " \t").TrimStart()) * 3 + Hash(("  " + text + " \n").TrimEnd());
        trimmedOf = Hash("xxyaxbyx".Trim('x', 'y')) + Hash("00120".TrimStart('0')) + Hash("1.500".TrimEnd('0'));
        repeated = Hash(new string('-', ticks % 9)) + Hash(new string('é', 3));
        char[] letters = text.ToCharArray();
        letters[0] = 'S';
        made = Hash(new string(letters));
        characters = letters.Length;

        last = text.LastIndexOf('n');
        lastText = text.LastIndexOf("an");
        lastNone = text.LastIndexOf("zz");
        from = text.IndexOf('o', 3);
        fromNone = text.IndexOf("Round", 1);

        same = text.Equals($"Round {ticks} of Many");
        sameNot = string.Equals(text, "round");
        alike = string.Equals("ROUND", text.Remove(5), StringComparison.OrdinalIgnoreCase);
        has = text.Contains("OF MANY", StringComparison.OrdinalIgnoreCase);
        starts = text.StartsWith("round", StringComparison.Ordinal);
        ends = text.EndsWith("many", StringComparison.OrdinalIgnoreCase);
        at = text.IndexOf("OF", StringComparison.OrdinalIgnoreCase);
        among = text[6..7].Equals("1") || ticks == 5;

        splitFull = Hash("a,,b,".Split(',', StringSplitOptions.RemoveEmptyEntries).ToList());
        splitAny = Hash("a,b;;c".Split(',', ';').ToList()) + Hash("a,b;;c".Split(new[] { ',', ';' }, StringSplitOptions.RemoveEmptyEntries).ToList());
        splitSpaces = Hash((" x  y" + ticks).Split().ToList());
        splitText = Hash("a--b----c".Split("--", StringSplitOptions.RemoveEmptyEntries).ToList());
        pieces = "k=v=w".Split('=').Length;

        int two = 2;
        middle = Hash(text[1..4]);
        tail = Hash(text[^4..]);
        head = Hash(text[..^two]);
        ends2 = Hash(text[two..^1]) + Hash(text[..]);
        int[] some = costs[1..^1];
        part = some.Length * 100 + some[0];
        whole = costs[..].Length * 10 + costs[two..].Length + costs[..two][1];
    }
}
