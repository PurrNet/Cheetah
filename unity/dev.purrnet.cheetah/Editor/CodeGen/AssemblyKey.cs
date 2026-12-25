using System;
using System.IO;
using System.Text;

namespace PurrNet.Cheetah.Kept
{
    // The key an assembly names as its lowering's (KeptLowerings.cs), from its file: a string of its code, so it is among
    // the strings its metadata holds (ECMA-335, II.24 and II.25). Those alone are read, a few hundred KB of a game's.
    static class AssemblyKey
    {
        // Null for a file with none: another compile's than the editor's, or one of no compiler with the lowering in it
        internal static string Of(string path)
        {
            try
            {
                using var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var reader = new BinaryReader(file);
                return In(Strings(reader));
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException)
            {
                return null; // Not there, or being written: a compile that ends is looked at again
            }
        }

        static string In(byte[] strings)
        {
            var mark = Encoding.Unicode.GetBytes(KeptLowerings.Mark);
            for (var at = Next(strings, mark, 0); at >= 0; at = Next(strings, mark, at + 2))
            {
                var from = at + mark.Length;
                if (from + KeptLowerings.KeyLength * 2 > strings.Length) return null;
                var key = Encoding.Unicode.GetString(strings, from, KeptLowerings.KeyLength * 2);
                var all = true;
                foreach (var c in key) all &= c >= '0' && c <= '9' || c >= 'a' && c <= 'f';
                if (all) return key;
            }
            return null;
        }

        static int Next(byte[] bytes, byte[] what, int from)
        {
            for (var at = Array.IndexOf(bytes, what[0], from); at >= 0 && at + what.Length <= bytes.Length; at = Array.IndexOf(bytes, what[0], at + 1))
            {
                var same = 1;
                while (same < what.Length && bytes[at + same] == what[same]) same++;
                if (same == what.Length) return at;
            }
            return -1;
        }

        const int Sections = 40, CliHeader = 14, Wide = 0x20b; // A section's header; the CLI header's directory; PE32+
        static readonly byte[] none = new byte[0];

        // The #US heap. Empty for a file that is no assembly
        static byte[] Strings(BinaryReader file)
        {
            uint At(long where)
            {
                file.BaseStream.Position = where;
                return file.ReadUInt32();
            }
            ushort ShortAt(long where)
            {
                file.BaseStream.Position = where;
                return file.ReadUInt16();
            }
            if (file.BaseStream.Length < 64 || ShortAt(0) != 0x5a4d) return none;
            long pe = At(60), optional = pe + 24;
            int sections = ShortAt(pe + 6);
            var first = optional + ShortAt(pe + 20);
            var directories = optional + (ShortAt(optional) == Wide ? 112 : 96);

            // Where in the file what is loaded at `address` is
            long InFile(uint address)
            {
                for (var i = 0; i < sections; i++)
                {
                    var section = first + i * Sections;
                    var loaded = At(section + 12);
                    if (address >= loaded && address < loaded + At(section + 16)) return At(section + 20) + (address - loaded);
                }
                throw new EndOfStreamException();
            }
            var cli = At(directories + CliHeader * 8);
            if (cli == 0) return none;
            var metadata = InFile(At(InFile(cli) + 8));
            var streams = metadata + 16 + At(metadata + 12);
            var count = ShortAt(streams + 2);
            var next = streams + 4;
            for (var i = 0; i < count; i++)
            {
                uint offset = At(next), size = At(next + 4);
                var name = new StringBuilder();
                file.BaseStream.Position = next + 8;
                for (var c = file.ReadByte(); c != 0; c = file.ReadByte()) name.Append((char)c);
                if (name.ToString() == "#US")
                {
                    file.BaseStream.Position = metadata + offset;
                    return file.ReadBytes((int)size);
                }
                next += 8 + (name.Length / 4 + 1) * 4;
            }
            return none;
        }
    }
}
