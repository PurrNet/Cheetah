// A [Local] field named on a line the match runs (PCS0585): the field is this machine's,
// which the match doesn't keep, send or check and no two machines hold the same, so a [Simulate], [On<T>] or [Command]
// method can't read or set it. Refused at the line, in the class's names, with where this machine runs it: an
// [On<T>, Local] method of the same event, `View(() => ...)` where it stands, or a [View] method; and where the line sets
// the match's own fields from it, that what the match decides is kept in fields that aren't [Local]. Said once a line.
// A [Local] field in a function a match method calls is purrc's to say, in Purr's names.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The lines already said, so a line that names the field twice, or holds another line that does, is said once
        readonly HashSet<SyntaxNode> localFieldLines = new HashSet<SyntaxNode>();

        // A [Local] field of a number the match has no type for (`[Local] ushort sequence`): it is this machine's alone,
        // so it stays plain C#'s own, and a line the match runs is refused as with any other [Local] field
        static bool IsLocalNumber(ISymbol member, ITypeSymbol type)
        {
            switch (type.SpecialType)
            {
                case SpecialType.System_SByte:
                case SpecialType.System_Int16:
                case SpecialType.System_UInt16:
                case SpecialType.System_UInt32:
                case SpecialType.System_UInt64:
                    return IsLocalMember(member);
                default:
                    return false;
            }
        }

        // `highScore` on a line of a [Simulate], [On<T>] or [Command] method, where it is a [Local] field. Null where it isn't
        string LocalFieldNamed(SyntaxNode at, ISymbol symbol)
        {
            if (localCode || code?.Method == null || !IsMatchCode()
                || FieldKind(symbol) != "local" && !IsLocalNumber(symbol, symbol is IFieldSymbol f ? f.Type : ((IPropertySymbol)symbol).Type))
                return null;
            var line = at.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault(s => !(s is BlockSyntax)) ?? (SyntaxNode)at;
            if (line.AncestorsAndSelf().Any(localFieldLines.Contains))
                return "default";
            localFieldLines.Add(line);
            var method = code.Method;
            bool set = at is ExpressionSyntax e && IsWritten(e);
            string said = $"`{symbol.Name}` is a [Local] field, which is different on each machine, so `{method.Name}` can't {(set ? "set" : "read")} it";
            string brief = Brief(line);
            string wrapped = !(line is StatementSyntax) ? "View(() => ...)" : line is ExpressionStatementSyntax statement ? $"View(() => {Brief(statement.Expression)});"
                : brief.EndsWith(";") || brief.EndsWith("}") ? $"View(() => {{ {brief} }});" : $"View(() => {{ {brief} ... }});";
            var heard = Has(method, "On") ? OnEventType(method) : null;
            string handler = null;
            if (heard != null)
            {
                string name = HandlerName(heard.Name);
                if (method.ContainingType.GetMembers(name).Any())
                    name += "Local";
                var p = method.Parameters.FirstOrDefault(x => Same(x.Type, heard));
                string param = p != null ? $"{EventDisplay(heard)} {p.Name}" : "";
                handler = $"`[On<{EventDisplay(heard)}>, Local] void {name}({param}) {{ ... }}`";
            }
            // What the line sets of the match's own fields, which every machine has to work out the same
            var matched = new SortedSet<string>(System.StringComparer.Ordinal);
            foreach (var node in line.DescendantNodesAndSelf())
            {
                var target = node is AssignmentExpressionSyntax a ? a.Left
                    : node is PostfixUnaryExpressionSyntax post && (post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression)) ? post.Operand
                    : node is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) ? pre.Operand
                    : null;
                if (target != null && model.GetSymbolInfo(Strip(target)).Symbol is ISymbol written && (written is IFieldSymbol || written is IPropertySymbol)
                    && IsIdentity(written.ContainingType) && FieldKind(written) is string kind && kind != "local" && kind != "unity")
                    matched.Add(written.Name);
            }
            if (matched.Count > 0)
            {
                string names = string.Join(", ", matched.Select(n => "`" + n + "`"));
                return RefuseAt(at, "PCS0585", said + $" to set {names}. Use a field that isn't [Local], or send the value in a [Command].");
            }
            return RefuseAt(at, "PCS0585", said + $". Wrap the line: `{wrapped}`" + (handler != null ? $", or move it to {handler}." : ", or move it to a [View] method."));
        }
    }
}
