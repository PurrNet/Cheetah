// The fixture's characters: a simulated `char` is a whole code point of four bytes in
// the match, and plain C# has its own of two. A fill hands a field, a list's element and a struct's field C#'s
// character of each, and a write of a [Local] field and a command's values send the match's.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public struct Stroke
    {
        public char key;
        public int at;
    }

    public class Sign : SimulatedIdentity
    {
        public char letter;
        public List<char> word;
        public Stroke last;
        [Local] public char cursor;
        [Local] public string shown;

        // Plain C#: what the sign shows, and a [Local] field written with a character
        void Update()
        {
            shown = letter + ":" + (word != null ? new string(word.ToArray()) : "") + ":" + last.key + last.at;
            cursor = last.key;
        }

        // A character as a command's value, and a list of them
        [Command]
        public void Press(char key, List<char> then, [Sender] PlayerID sender = default)
        {
            last.key = key;
        }
    }
}
