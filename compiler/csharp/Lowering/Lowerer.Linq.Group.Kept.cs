// The groups of a GroupBy read for their keys, counts, totals, least and greatest alone: each row adds to those of its
// group in the loop that groups them, and no group keeps its rows (`groupSums[place] += i.weight`), as the dictionary
// of totals a person writes does. A read of a group anywhere else keeps the rows (Lowerer.Linq.Group.cs), as does a
// value that could come out otherwise worked out there: one of more than the row's own numbers.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Each read of a group that is kept: the groups' rows' name (which nothing declares), the list of what is kept,
        // and whether it is a float's total, added up in a double
        readonly Dictionary<SyntaxNode, (string Rows, string List, bool Single)> groupKept = new Dictionary<SyntaxNode, (string, string, bool)>();

        // The chains over a group in what follows a GroupBy (`each`: the `foreach` over the groups), where each can be
        // kept as the rows go by. Null where the rows are needed.
        List<LinqChain> GroupReads(LinqChain tail, ForEachStatementSyntax each)
        {
            var parts = new List<SyntaxNode>();
            foreach (var step in tail.Steps)
            {
                if (StepName(step, model) == "GroupBy")
                    return null;
                parts.Add(step is InvocationExpressionSyntax call ? call.ArgumentList : step);
            }
            if (tail.End != null)
                parts.Add(tail.End.ArgumentList);
            var names = parts.SelectMany(part => part.DescendantNodesAndSelf()).OfType<IdentifierNameSyntax>().ToList();
            if (each != null && model.GetDeclaredSymbol(each) is ILocalSymbol variable && IsGroup(variable.Type))
                names.AddRange(each.Statement.Under<IdentifierNameSyntax>().Where(n => SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(n).Symbol, variable)));
            var reads = new List<LinqChain>();
            foreach (var name in names)
            {
                if (!IsGroup(model.GetTypeInfo(name).Type))
                    continue;
                // (The groups of another chain, inside a lambda of this one)
                if (model.GetSymbolInfo(name).Symbol is IParameterSymbol { ContainingSymbol: IMethodSymbol lambda } && lambda.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().Parent?.Parent?.Parent is InvocationExpressionSyntax of
                    && IsLinq(model.GetSymbolInfo(of).Symbol as IMethodSymbol) && of != tail.End && !tail.Steps.Contains(of))
                    continue;
                if (!(name.Parent is MemberAccessExpressionSyntax member) || member.Expression != name)
                    return null;
                if (member.Name.Identifier.ValueText == "Key")
                    continue;
                if (!(member.Parent is InvocationExpressionSyntax read) || !(ChainOf(read, model) is LinqChain chain) || !Keeps(chain, read, name))
                    return null;
                reads.Add(chain);
            }
            return reads;
        }

        // Whether a chain over a group is a count, a total, a least or a greatest of its rows' own numbers.
        bool Keeps(LinqChain chain, InvocationExpressionSyntax read, IdentifierNameSyntax group)
        {
            if (chain.End != read || chain.Source != group || chain.Steps.Count > 0)
                return false;
            // (In a lambda of a row's: said where it is written)
            if (read.Ancestors().OfType<AnonymousFunctionExpressionSyntax>().FirstOrDefault() is AnonymousFunctionExpressionSyntax within
                && model.GetSymbolInfo(group).Symbol is IParameterSymbol && !(model.GetSymbolInfo(within).Symbol is IMethodSymbol m && m.Parameters.Any(p => IsGroup(p.Type))))
                return false;
            string end = EndName(read, model);
            var arguments = read.ArgumentList.Arguments;
            if (!(end is "Count" or "Sum" or "Min" or "Max") || arguments.Count > 1)
                return false;
            if (end != "Count" && !Totalled(model.GetTypeInfo(read).Type))
                return false;
            return arguments.Count == 0
                || LambdaOf(read) is LambdaExpressionSyntax lambda && lambda.ExpressionBody != null && ParameterOf(lambda, model) is ISymbol row && OfRow(lambda.ExpressionBody, row);
        }

        // Whether an expression is of a row's own numbers and constants alone, by operators that always have a result:
        // the same whenever it is worked out, whether or not its value is then read.
        bool OfRow(ExpressionSyntax e, ISymbol row)
        {
            e = Strip(e);
            if (model.GetConstantValue(e).HasValue)
                return true;
            switch (e)
            {
                case IdentifierNameSyntax name:
                    return SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(name).Symbol, row);
                case MemberAccessExpressionSyntax member:
                    return model.GetSymbolInfo(member).Symbol is IFieldSymbol field && !field.IsStatic
                        && model.GetTypeInfo(member.Expression).Type?.IsValueType == true && OfRow(member.Expression, row);
                case PrefixUnaryExpressionSyntax unary when unary.Kind() is SyntaxKind.UnaryMinusExpression or SyntaxKind.UnaryPlusExpression or SyntaxKind.LogicalNotExpression or SyntaxKind.BitwiseNotExpression:
                    return OwnOperator(unary) && OfRow(unary.Operand, row);
                case BinaryExpressionSyntax binary when binary.Kind() is SyntaxKind.AddExpression or SyntaxKind.SubtractExpression or SyntaxKind.MultiplyExpression
                        or SyntaxKind.LogicalAndExpression or SyntaxKind.LogicalOrExpression or SyntaxKind.EqualsExpression or SyntaxKind.NotEqualsExpression
                        or SyntaxKind.LessThanExpression or SyntaxKind.LessThanOrEqualExpression or SyntaxKind.GreaterThanExpression or SyntaxKind.GreaterThanOrEqualExpression
                        or SyntaxKind.BitwiseAndExpression or SyntaxKind.BitwiseOrExpression or SyntaxKind.ExclusiveOrExpression:
                    return OwnOperator(binary) && OfRow(binary.Left, row) && OfRow(binary.Right, row);
                case ConditionalExpressionSyntax either:
                    return OfRow(either.Condition, row) && OfRow(either.WhenTrue, row) && OfRow(either.WhenFalse, row);
            }
            return false;
        }

        // An operator of the language's own, over numbers, flags and enums: no method of the code's.
        bool OwnOperator(ExpressionSyntax e) =>
            model.GetSymbolInfo(e).Symbol is IMethodSymbol method && method.MethodKind == MethodKind.BuiltinOperator && method.Parameters.All(p => p.Type.IsValueType);

        // What each read of the groups keeps: its list (into `lines`), what a new group starts it with, and what a row
        // does to it. Two reads of the same keep one. `value` is what a row gives its group, `plain` where that is the
        // row itself.
        void GroupKept(List<LinqChain> reads, SyntaxNode step, string rows, string place, string value, bool plain, List<string> lines, List<string> starts, List<string> added)
        {
            var same = new Dictionary<string, string>(StringComparer.Ordinal);
            // A value worked out for the row (`group i.weight * 2 by ...`), once where it is read
            string row = value;
            if (!plain && reads.Any(read => read.End.ArgumentList.Arguments.Count > 0 || EndName(read.End, model) != "Count"))
            {
                row = ChainName("groupValue", step);
                added.Add("var " + row + " = " + value + ";");
            }
            foreach (var read in reads)
            {
                string end = EndName(read.End, model), given = row;
                if (LambdaOf(read.End) is LambdaExpressionSyntax lambda)
                {
                    renamed[ParameterOf(lambda, model)] = row;
                    given = Expression(LambdaBody(lambda));
                }
                else if (end == "Count")
                    given = null;
                var type = model.GetTypeInfo(read.End).Type;
                bool single = end == "Sum" && type.SpecialType == SpecialType.System_Single;
                string known = end + " " + type.SpecialType + " " + given;
                if (!same.TryGetValue(known, out var list))
                {
                    same[known] = list = ChainName(end switch { "Count" => "groupCounts", "Sum" => "groupSums", "Min" => "groupLeast", _ => "groupGreatest" }, read.End);
                    // (C# adds floats up in a double, and gives the float nearest the total)
                    lines.Add("mut List<" + (single ? "double" : TypeName(type, read.End)) + "> " + list + " = [];");
                    starts.Add(list + ".Add(" + (end is "Min" or "Max" ? Extreme(type, end == "Min") : "0") + ");");
                    string at = list + "[" + place + "]";
                    added.Add(end switch
                    {
                        "Count" => (given == null ? "" : "if (" + given + ") ") + at + " += 1;",
                        "Sum" => at + " += " + (single ? "double(" + given + ")" : given) + ";",
                        _ => at + " = Math." + end + "(" + at + ", " + given + ");",
                    });
                }
                groupKept[read.End] = (rows, list, single);
            }
        }

        // A read of a group that is kept: its list at the group's place. Null where the chain is no such one.
        string GroupRead(LinqChain chain, InvocationExpressionSyntax call)
        {
            if (!groupKept.TryGetValue(call, out var kept))
                return null;
            // (A total as the key of a kept sort is refused, as any loop over a group there is)
            if (groupSorting && !(EndName(call, model) == "Count" && call.ArgumentList.Arguments.Count == 0))
                return null;
            string rows = Expression(chain.Source);
            if (!rows.StartsWith(kept.Rows + "[", StringComparison.Ordinal))
                return null;
            string read = kept.List + rows.Substring(kept.Rows.Length);
            return kept.Single ? "float(" + read + ")" : read;
        }
    }
}
