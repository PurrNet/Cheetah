using PurrNet.Cheetah;

// Every character there is, a part of them each tick: what .NET says of each is what the simulation says
public class Letters : SimulatedIdentity
{
    public int ticks;
    public int digits, letters, either, uppers, lowers, spaces;
    public int digitHash, letterHash, eitherHash, upperHash, lowerHash, spaceHash;
    public int cased, score;
    public char next = 'x';

    static int Mix(int hash, int value) => (hash * 31 + value) % 1000003;

    [Simulate]
    void Tick()
    {
        int from = ticks * 1700;
        ticks++;
        for (int i = from; i < from + 1700 && i < 65536; i++)
        {
            char c = (char)i;
            if (char.IsDigit(c)) { digits++; digitHash = Mix(digitHash, i); }
            if (char.IsLetter(c)) { letters++; letterHash = Mix(letterHash, i); }
            if (char.IsLetterOrDigit(c)) { either++; eitherHash = Mix(eitherHash, i); }
            if (char.IsUpper(c)) { uppers++; upperHash = Mix(upperHash, i); }
            if (char.IsLower(c)) { lowers++; lowerHash = Mix(lowerHash, i); }
            if (char.IsWhiteSpace(c)) { spaces++; spaceHash = Mix(spaceHash, i); }
        }
        // The case of ASCII's letters, and what is no letter
        for (int i = 0; i < 128; i++)
            cased = Mix(cased, char.ToUpper((char)i) * 128 + char.ToLowerInvariant((char)i));
        score = 0;
        foreach (char c in $"a{ticks}B c")
            score = score * 3 + (char.IsDigit(c) ? c - '0' : char.IsUpper(c) ? 2 : char.IsWhiteSpace(c) ? 1 : 0);
        next = char.IsLetter(next) && next < 'z' ? (char)(next + 1) : 'a';
    }
}
