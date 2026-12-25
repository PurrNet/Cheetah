// The words each file has, so that a search of the whole assembly for a name walks only the files that have it.
// There are some forty such searches (a field's uses, a method's calls, the places a tag is named), and in a game
// with a thousand plain files nearly every file has none of the names any of them asks for

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Runtime.CompilerServices;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Each word of a file's text as a number, in order. By the file, which a compilation keeps from the one before
        // it: the generator, the analyzer and an editor's next key each read only the files that changed.
        static readonly ConditionalWeakTable<SyntaxTree, int[]> words = new ConditionalWeakTable<SyntaxTree, int[]>();

        // Whether a file may have a word: a name as the code has it, a keyword, or a string that is a name. False is
        // certain; true is a reason to look (the word may be in a comment, or another with the same number).
        static bool MayHave(SyntaxTree tree, string word) => Array.BinarySearch(WordsOf(tree), WordNumber(word, 0, word.Length)) >= 0;

        internal static bool MayHaveAny(SyntaxTree tree, IEnumerable<string> any)
        {
            var has = WordsOf(tree);
            return any.Any(word => Array.BinarySearch(has, WordNumber(word, 0, word.Length)) >= 0);
        }

        // The same, of many words asked of every file
        static bool MayHaveAny(SyntaxTree tree, int[] numbers)
        {
            var has = WordsOf(tree);
            foreach (int number in numbers)
                if (Array.BinarySearch(has, number) >= 0)
                    return true;
            return false;
        }

        static int[] WordNumbers(IEnumerable<string> words) => words.Select(word => WordNumber(word, 0, word.Length)).ToArray();

        // Every file's, read on all the machine's threads before they are asked for one by one
        internal static void ReadWords(IEnumerable<SyntaxTree> trees, System.Threading.CancellationToken cancel) =>
            System.Threading.Tasks.Parallel.ForEach(trees, new System.Threading.Tasks.ParallelOptions { CancellationToken = cancel }, tree => WordsOf(tree));

        internal static int[] WordsOf(SyntaxTree tree) => words.GetValue(tree, WordsRead);

        static int[] WordsRead(SyntaxTree tree)
        {
            var text = tree.GetText().ToString();
            var found = new HashSet<int>();
            bool spelledOtherwise = false;
            for (int at = 0; at < text.Length;)
            {
                char c = text[at];
                spelledOtherwise |= c == '\\' && at + 1 < text.Length && (text[at + 1] == 'u' || text[at + 1] == 'U' || text[at + 1] == 'x')
                    || c > 127 && char.GetUnicodeCategory(c) == UnicodeCategory.Format;
                if (!IsWordPart(c))
                {
                    at++;
                    continue;
                }
                int from = at;
                while (at < text.Length && IsWordPart(text[at]))
                    at++;
                found.Add(WordNumber(text, from, at));
            }
            // A name or a string written with escapes, or with characters C# leaves out of it (`St\u0061rt`), is another
            // word as the compiler reads it
            if (spelledOtherwise)
                foreach (var token in tree.GetRoot().DescendantTokens(descendIntoTrivia: true))
                    if (token.IsKind(SyntaxKind.IdentifierToken) || token.IsKind(SyntaxKind.StringLiteralToken))
                        found.Add(WordNumber(token.ValueText, 0, token.ValueText.Length));
            var numbers = found.ToArray();
            Array.Sort(numbers);
            return numbers;
        }

        static bool IsWordPart(char c) =>
            c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_'
            || c > 127 && char.GetUnicodeCategory(c) != UnicodeCategory.Format && SyntaxFacts.IsIdentifierPartCharacter(c);

        static int WordNumber(string text, int from, int to)
        {
            uint number = 2166136261;
            for (int at = from; at < to; at++)
                number = unchecked((number ^ text[at]) * 16777619);
            return unchecked((int)number);
        }
    }
}
