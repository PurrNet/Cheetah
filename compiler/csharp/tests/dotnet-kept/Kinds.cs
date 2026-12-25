using System;
using System.Linq;
using PurrNet.Cheetah;

public enum Ware { None, Sword, Shield, Potion = 7, Key }
public enum Slot : byte { Head = 1, Hand = 2, Foot = 4 }
[Flags] public enum Mood { Calm = 0, Angry = 1, Afraid = 2, Hungry = 4, Lost = Afraid | Hungry }

// .NET's functions of an enum's names
public class Kinds : SimulatedIdentity
{
    static readonly string[] Texts =
    {
        "Sword", "sword", " Potion ", "7", "-3", "+2", "300", "", " ", "Sword,Shield", "shield , KEY", "Sword,", "Angry, Lost", "Nope", "1x", "Hand", "99999999999", "None",
    };
    static readonly string[] Numbers = { "12", " 12", "12 ", "+5", "-5", "+-5", "-+5", "++5", "+", "-", "", "  +7 ", "+ 7", "1.5", " +2.25 ", "x", "007", "2147483648" };
    public int ticks, parsed, wares, slots, moods, loose, failed, defined, definedInt, definedText, definedFlags, names, values, kept, counted, every;
    public int nameHash, noNameHash, allHash, slotNameHash, whole, fraction, numbers;
    public string name = "", noName = "", all = "", slotName = "";

    [Simulate]
    void Tick()
    {
        ticks++;
        string text = Texts[ticks % Texts.Length];
        parsed = 0;
        if (Enum.TryParse<Ware>(text, out var ware)) { parsed |= 1; wares = wares * 31 + (int)ware; }
        else failed = failed * 3 + (int)ware + 1;
        if (Enum.TryParse(text, true, out Ware any)) { parsed |= 2; loose = loose * 31 + (int)any; }
        if (Enum.TryParse(text, ignoreCase: false, out Slot slot)) { parsed |= 4; slots = slots * 31 + (int)slot; }
        if (Enum.TryParse(text, out Mood mood)) { parsed |= 8; moods = moods * 31 + (int)(mood & Mood.Lost); }
        var asked = (Ware)(ticks % 10);
        defined = Enum.IsDefined(typeof(Ware), asked) ? defined + 1 : defined;
        definedInt = Enum.IsDefined(typeof(Ware), ticks - 2) ? definedInt * 2 + 1 : definedInt;
        definedText += Enum.IsDefined(typeof(Ware), text) ? ticks : 0;
        definedFlags += Enum.IsDefined(typeof(Mood), ticks % 9) ? ticks : 0;
        name = Enum.GetName(typeof(Ware), asked) ?? "";
        noName = Enum.GetName(typeof(Ware), (Ware)(3 + ticks % 5)) ?? "none";
        slotName = Enum.GetName((Slot)(1 << ticks % 3));
        all = string.Join("|", Enum.GetNames(typeof(Ware)));
        names = Enum.GetNames(typeof(Mood)).Length + Enum.GetNames(typeof(Slot))[ticks % 3].Length;
        values = Enum.GetValues(typeof(Ware)).Length;
        kept = Enum.GetValues(typeof(Ware)).Cast<Ware>().Count(w => (int)w > ticks % 9);
        counted = Enum.GetValues(typeof(Ware)).Cast<Ware>().Where(w => w != Ware.None).Sum(w => (int)w);
        foreach (string each in Enum.GetNames(typeof(Slot))) every += each.Length;
        if (int.TryParse(Numbers[ticks % Numbers.Length], out int number)) numbers += ticks;
        whole = whole * 7 + number;
        if (float.TryParse(Numbers[ticks % Numbers.Length], out float real)) numbers += ticks * 100;
        fraction = fraction * 7 + (real < 1000f ? (int)(real * 8) : 3);
        nameHash = nameHash * 7 + Hash(name);
        noNameHash = noNameHash * 7 + Hash(noName);
        allHash = Hash(all);
        slotNameHash = slotNameHash * 7 + Hash(slotName);
    }

    static int Hash(string text)
    {
        int hash = 17;
        foreach (char c in text) hash = hash * 31 + c;
        return hash;
    }
}
