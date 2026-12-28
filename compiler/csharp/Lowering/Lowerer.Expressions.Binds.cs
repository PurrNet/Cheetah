// The one place that puts parentheses. C#'s tree says what goes with what, and the text is Purr's: where what an operand
// lowered to binds looser than the operand did (`checked(a + b) * c`, `kind is 1 or 2 && armed`), it is in parentheses.
// Purr's operators bind as C#'s do, so text that is as C# wrote it needs none.

using System;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // How tightly text binds, loosest first
        enum Binds
        {
            Any, Choice, Coalesce, Or, And, BitOr, BitXor, BitAnd, Equality, Relational, Shift, Sum, Product, Switch, Unary, Primary,
        }

        static readonly (string Text, Binds As)[] BindingOperators =
        {
            (" ? ", Binds.Choice), (" ?? ", Binds.Coalesce), (" || ", Binds.Or), (" && ", Binds.And), (" | ", Binds.BitOr), (" ^ ", Binds.BitXor), (" & ", Binds.BitAnd),
            (" == ", Binds.Equality), (" != ", Binds.Equality), (" < ", Binds.Relational), (" <= ", Binds.Relational), (" > ", Binds.Relational), (" >= ", Binds.Relational),
            (" is ", Binds.Relational), (" has ", Binds.Relational), (" << ", Binds.Shift), (" >> ", Binds.Shift), (" + ", Binds.Sum), (" - ", Binds.Sum),
            (" * ", Binds.Product), (" / ", Binds.Product), (" % ", Binds.Product), (" switch ", Binds.Switch),
        };

        static Binds Tighter(Binds than) => than + 1;

        // The loosest text an expression's place takes as it is
        static Binds TakenAt(ExpressionSyntax e)
        {
            switch (e.Parent)
            {
                case BinaryExpressionSyntax b:
                {
                    var binds = b.Kind() switch
                    {
                        SyntaxKind.CoalesceExpression => Binds.Coalesce,
                        SyntaxKind.LogicalOrExpression => Binds.Or,
                        SyntaxKind.LogicalAndExpression => Binds.And,
                        SyntaxKind.BitwiseOrExpression => Binds.BitOr,
                        SyntaxKind.ExclusiveOrExpression => Binds.BitXor,
                        SyntaxKind.BitwiseAndExpression => Binds.BitAnd,
                        SyntaxKind.EqualsExpression or SyntaxKind.NotEqualsExpression => Binds.Equality,
                        SyntaxKind.LeftShiftExpression or SyntaxKind.RightShiftExpression => Binds.Shift,
                        SyntaxKind.AddExpression or SyntaxKind.SubtractExpression => Binds.Sum,
                        SyntaxKind.MultiplyExpression or SyntaxKind.DivideExpression or SyntaxKind.ModuloExpression => Binds.Product,
                        _ => Binds.Relational,
                    };
                    // `a && (b && c)` is `a && b && c`; the others group to the left, and `??` to the right
                    return binds is Binds.And or Binds.Or || b.Left == e != (binds == Binds.Coalesce) ? binds : Tighter(binds);
                }
                case ConditionalExpressionSyntax c when c.Condition == e:
                case InterpolationSyntax _: // (`:` would start a format)
                    return Binds.Coalesce;
                case IsPatternExpressionSyntax _:
                    return Binds.Relational;
                case SwitchExpressionSyntax _:
                case PrefixUnaryExpressionSyntax _:
                case AwaitExpressionSyntax _:
                    return Binds.Unary;
                case MemberAccessExpressionSyntax m when m.Expression == e:
                case ElementAccessExpressionSyntax el when el.Expression == e:
                case PostfixUnaryExpressionSyntax _:
                    return Binds.Primary;
            }
            return Binds.Any;
        }

        // The loosest operator of `text` that is in no brackets and no quotes
        static Binds Loosest(string text)
        {
            var loosest = text.Length > 0 && (text[0] == '-' || text[0] == '!' || text[0] == '~' || text.StartsWith("await ", StringComparison.Ordinal)) ? Binds.Unary : Binds.Primary;
            int depth = 0;
            for (int i = 0; i < text.Length; i++)
            {
                char c = text[i];
                if (c == '"' || c == '\'')
                    i = Quoted(text, i);
                else if (c == '(' || c == '[' || c == '{')
                    depth++;
                else if (c == ')' || c == ']' || c == '}')
                    depth--;
                else if (c == ' ' && depth == 0)
                    foreach (var (op, binds) in BindingOperators)
                        if (binds < loosest && string.CompareOrdinal(text, i, op, 0, op.Length) == 0)
                            loosest = binds;
            }
            return loosest;
        }

        // Where the quote that opens at `at` closes. A text with values in it (`$"{a["x"]}"`) may have quotes in them.
        static int Quoted(string text, int at)
        {
            char quote = text[at];
            bool holds = at > 0 && text[at - 1] == '$';
            int i = at + 1;
            for (; i < text.Length && text[i] != quote; i++)
            {
                if (text[i] == '\\')
                    i++;
                else if (holds && text[i] == '{')
                {
                    if (i + 1 < text.Length && text[i + 1] == '{')
                    {
                        i++;
                        continue;
                    }
                    for (int depth = 1; depth > 0 && ++i < text.Length;)
                    {
                        if (text[i] == '"' || text[i] == '\'')
                            i = Quoted(text, i);
                        else if (text[i] == '{')
                            depth++;
                        else if (text[i] == '}')
                            depth--;
                    }
                }
            }
            return i;
        }

        // What `e` lowered to, as its place takes it
        static string AsOperand(ExpressionSyntax e, string text)
        {
            var taken = TakenAt(e);
            return taken == Binds.Any || Loosest(text) >= taken ? text : "(" + text + ")";
        }
    }
}
