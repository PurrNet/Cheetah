// A file as the porter reads and writes it: its bytes, its encoding and byte-order mark, its line ending, kept as they
// were. The text in between is edited as Roslyn's trees and text changes edit it, so comments and blank lines stay
// where they were.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp.Porting
{
    sealed class PortText
    {
        public string Path;
        public byte[] Bytes;          // As read
        public byte[] Preamble;       // The byte-order mark it had, or none
        public Encoding Encoding;     // What its text is in
        public string Original;       // Its text as read
        public string Text;           // ...as the port has it now
        public bool Chosen;           // Asked for, or brought in: ported. Otherwise only compiled beside the others
        public bool Named;            // Named by itself, not found in a folder
        public string BroughtIn;      // Why a file nobody chose is ported too, or null
        public bool Apart;            // In an `Editor` folder: Unity compiles it into the editor's assembly, never with the game's

        // Whether a path is in a folder named `Editor`, whose scripts Unity compiles into the editor's assembly
        public static bool InEditorFolder(string path) => path.Replace('\\', '/').Split('/').Reverse().Skip(1).Contains("Editor");

        public static PortText Read(string path, byte[] bytes)
        {
            var file = new PortText { Path = path, Bytes = bytes };
            int skip = 0;
            if (bytes.Length >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
            {
                file.Encoding = new UTF8Encoding(false);
                skip = 3;
            }
            else if (bytes.Length >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
            {
                file.Encoding = new UnicodeEncoding(false, false);
                skip = 2;
            }
            else if (bytes.Length >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
            {
                file.Encoding = new UnicodeEncoding(true, false);
                skip = 2;
            }
            else
            {
                // UTF-8 with no mark, which is what Unity and every IDE write; a file that isn't UTF-8 is read as Latin-1,
                // whose bytes come back as they were
                file.Encoding = new UTF8Encoding(false, true);
                try
                {
                    file.Encoding.GetString(bytes);
                }
                catch (DecoderFallbackException)
                {
                    file.Encoding = Encoding.GetEncoding("iso-8859-1");
                }
            }
            file.Preamble = bytes.Take(skip).ToArray();
            file.Original = file.Text = file.Encoding.GetString(bytes, skip, bytes.Length - skip);
            return file;
        }

        // The bytes of the text as it is now, in the file's encoding, after its mark
        public byte[] Write()
        {
            if (Text == Original)
                return Bytes;
            var body = Encoding.GetBytes(Text);
            var all = new byte[Preamble.Length + body.Length];
            Preamble.CopyTo(all, 0);
            body.CopyTo(all, Preamble.Length);
            return all;
        }

        // The file's own line ending, as the most of its lines end
        public string Newline
        {
            get
            {
                int crlf = 0, lf = 0;
                for (int i = 0; i < Text.Length; i++)
                {
                    if (Text[i] != '\n')
                        continue;
                    if (i > 0 && Text[i - 1] == '\r')
                        crlf++;
                    else
                        lf++;
                }
                return crlf > lf ? "\r\n" : "\n";
            }
        }
    }

    // Edits of one file that don't overlap, taken in the order they come: one that meets an edit already taken waits for
    // the next round, where it is worked out again from the text as it is then.
    sealed class PortEdits
    {
        readonly List<TextChange> taken = new List<TextChange>();

        public IReadOnlyList<TextChange> Taken => taken;

        public bool Take(IEnumerable<TextChange> changes)
        {
            var list = changes.ToList();
            if (list.Count == 0)
                return false;
            foreach (var change in list)
                foreach (var other in taken)
                    if (Meets(change.Span, other.Span))
                        return false;
            taken.AddRange(list);
            return true;
        }

        // Two spans meet where they overlap, or where both insert at one place
        static bool Meets(TextSpan a, TextSpan b) =>
            a.Start < b.End && b.Start < a.End || a.Start == b.Start || a.IsEmpty && a.Start > b.Start && a.Start < b.End || b.IsEmpty && b.Start > a.Start && b.Start < a.End;

        public string Apply(string text) => SourceText.From(text).WithChanges(taken.OrderBy(c => c.Span.Start)).ToString();
    }
}
