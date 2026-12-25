namespace PurrNet.Cheetah.Unity
{
    // What C# adds to purr/embed.h's structs, whose bytes are in PurrNative.g.cs

    public unsafe partial struct PurrEmbedInput
    {
        // What a script or the console let go isn't pressed either
        internal void PressedAreHeld()
        {
            for (var i = 0; i < 16; i++) keysPressed[i] &= keys[i];
            mousePressed &= mouseButtons;
            gamepadPressed &= gamepadButtons;
        }

        // Holds the key named as the Input System names it ("a", "space", "leftArrow": PurrInputReader.Keys), or lets
        // it go: false for a name Purr's keyboard hasn't.
        public bool Hold(string key, bool held = true)
        {
            var i = System.Array.IndexOf(PurrInputReader.Keys, key);
            if (i < 0) return false;
            if (held) keys[i / 8] |= (byte)(1 << (i % 8));
            else keys[i / 8] &= (byte)~(1 << (i % 8));
            return true;
        }
    }

    public unsafe partial struct PurrTravel
    {
        // Why the match can't pause now, "" when it can
        public string why
        {
            get { fixed (byte* p = whyBytes) return PurrFixedText.Of(p, TextBytes); }
        }

        // Why the last recording given to replay wasn't, "" when it was
        public string refused
        {
            get { fixed (byte* p = refusedBytes) return PurrFixedText.Of(p, TextBytes); }
        }
    }

    public unsafe partial struct PurrEmbedNetwork
    {
        public PurrNetworkAsk Ask => (PurrNetworkAsk)ask;

        // Join: what the game passed Session.Join. It makes a string: read it when `serial` changes, not every frame
        public string Text
        {
            get { fixed (byte* p = text) return PurrFixedText.Of(p, TextBytes); }
        }
    }

    unsafe partial struct PurrEmbedCheckpoint
    {
        // "2 fields reset; 1 entity dropped with the scene Arena", "" for nothing
        internal string lost
        {
            get { fixed (byte* p = lostBytes) return PurrFixedText.Of(p, LostBytes); }
        }

        // The whole sentence, or why nothing was saved or loaded
        internal string said
        {
            get { fixed (byte* p = saidBytes) return PurrFixedText.Of(p, TextBytes); }
        }
    }

    // UTF-8 up to its 0, in a field of so many bytes
    static unsafe class PurrFixedText
    {
        internal static string Of(byte* bytes, int most)
        {
            var n = 0;
            while (n < most && bytes[n] != 0) n++;
            return System.Text.Encoding.UTF8.GetString(bytes, n);
        }
    }
}
