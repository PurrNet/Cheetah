// .NET's collections past what the simulation's lists, maps and sets have under the same names. A list's AddRange,
// RemoveAll, Reverse and Sort() are the loops they are, written where the statement stands; Find, FindLast, Exists,
// TrueForAll, FindAll and FindIndex are a chain's loop (Lowerer.Linq.cs). A Queue<T> and a Stack<T> are a list in a
// struct of the simulation's, written into the game once where one is used: a queue keeps the place of its first
// element beside the list, so taking one moves nothing. A set's UnionWith and ExceptWith, a dictionary's TryAdd,
// GetValueOrDefault, Keys and Values are written with what a map and a set have.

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
        static bool IsQueue(ITypeSymbol type) => IsCollection(type, "Queue");
        static bool IsStack(ITypeSymbol type) => IsCollection(type, "Stack");

        const string QueueCode =
            "// .NET's Queue<T>: a list, and the place of its first element beside it, so that taking one moves nothing. What\n" +
            "// was taken is cleared, and its place dropped once those are half of the list (and 16 at least): each element is\n" +
            "// moved once at most.\n" +
            "// An empty queue gives the type's zero where .NET throws.\n" +
            "[InPlace]\n" +
            "struct Queue<T>\n" +
            "{\n" +
            "    List<T> items;\n" +
            "    int head;\n" +
            "\n" +
            "    int Count() { return items.count - head; }\n" +
            "    mut void Enqueue(T item) { items.Add(item); }\n" +
            "    T Peek()\n" +
            "    {\n" +
            "        T none = default;\n" +
            "        return head < items.count ? items[head] : none;\n" +
            "    }\n" +
            "    mut T Dequeue()\n" +
            "    {\n" +
            "        T none = default;\n" +
            "        if (head >= items.count) return none;\n" +
            "        T item = items[head];\n" +
            "        items[head] = none;\n" +
            "        head += 1;\n" +
            "        if (head == items.count)\n" +
            "        {\n" +
            "            items.Clear();\n" +
            "            head = 0;\n" +
            "        }\n" +
            "        else if (head >= 16 && head * 2 >= items.count)\n" +
            "        {\n" +
            "            for (int i = head; i < items.count; i++) items[i - head] = items[i];\n" +
            "            items.Resize(items.count - head);\n" +
            "            head = 0;\n" +
            "        }\n" +
            "        return item;\n" +
            "    }\n" +
            "    mut void Clear()\n" +
            "    {\n" +
            "        items.Clear();\n" +
            "        head = 0;\n" +
            "    }\n" +
            "}\n";

        const string QueueContainsCode =
            "// .NET's Queue<T>.Contains: every element still in the queue is looked at.\n" +
            "bool QueueContains<T>(Queue<T> queue, T item)\n" +
            "{\n" +
            "    for (int i = queue.head; i < queue.items.count; i++)\n" +
            "    {\n" +
            "        if (queue.items[i] == item) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n";

        const string StackCode =
            "// .NET's Stack<T>: a list whose last element is the top. An empty stack gives the type's zero where .NET throws.\n" +
            "[InPlace]\n" +
            "struct Stack<T>\n" +
            "{\n" +
            "    List<T> items;\n" +
            "\n" +
            "    int Count() { return items.count; }\n" +
            "    mut void Push(T item) { items.Add(item); }\n" +
            "    T Peek()\n" +
            "    {\n" +
            "        T none = default;\n" +
            "        return items.count > 0 ? items[items.count - 1] : none;\n" +
            "    }\n" +
            "    mut T Pop()\n" +
            "    {\n" +
            "        mut T top = default;\n" +
            "        if (items.count == 0) return top;\n" +
            "        top = items[items.count - 1];\n" +
            "        items.Resize(items.count - 1);\n" +
            "        return top;\n" +
            "    }\n" +
            "    mut void Clear() { items.Clear(); }\n" +
            "}\n";

        // `Queue<T>` or `Stack<T>` as the simulation names it, with its struct written into the game.
        string QueueOrStackType(INamedTypeSymbol type, SyntaxNode at) => QueueOrStackOf(type, TypeName(type.TypeArguments[0], at));

        string QueueOrStackOf(INamedTypeSymbol type, string of)
        {
            if (IsQueue(type))
                Use("Queue", QueueCode);
            else
                Use("Stack", StackCode);
            return type.Name + "<" + of + ">";
        }

        // `new Queue<T>()`, `new Stack<T>(items)`: empty, or holding a list's elements in its order.
        string NewQueueOrStack(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            string name = TypeOf(GodotGoesTo(creation, model), type, creation);
            if (creation.Initializer != null && creation.Initializer.Expressions.Count > 0)
                return RefuseAt(creation.Initializer, "PCS0551", $"A {type.Name} can't have a collection initializer. Add items after creating it, with `{(IsQueue(type) ? "Enqueue" : "Push")}`.");
            if (args.Count == 0)
                return name + " { }";
            var from = model.GetTypeInfo(args[0].Expression).Type;
            // A capacity means nothing to the simulation
            if (args.Count == 1 && from?.SpecialType == SpecialType.System_Int32)
                return WithRoom(creation, type, args[0].Expression, name + " { }");
            if (args.Count == 1 && (IsCollection(from, "List") || from is IArrayTypeSymbol))
                return name + " { items = " + CopiedOf(args[0].Expression) + " }";
            // A queue's copy holds the other's elements in its order. A stack's holds them upside down in C#, which
            // pushes what a foreach over the other gives, from its top: no one line of the simulation's is that
            if (args.Count == 1 && from is INamedTypeSymbol same && Same(same.OriginalDefinition, type.OriginalDefinition))
                return IsQueue(type) ? Copied(args[0].Expression)
                    : RefuseAt(creation, "PCS0551", $"Copying a Stack this way reverses it. Push each item instead: `var copy = new Stack<...>(); foreach (var item in {Short(args[0].Expression)}) copy.Push(item);`");
            return RefuseAt(creation, "PCS0551", $"A {type.Name} can't be made from `{Short(args[0].Expression)}`, which is {Described(from)}. Create it empty and `{(IsQueue(type) ? "Enqueue" : "Push")}` each item in a loop.");
        }

        // ---- A member and a call of a queue's or a stack's ----

        string QueueOrStackCall(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            bool queue = IsQueue(method.ContainingType);
            var args = call.ArgumentList.Arguments;
            // (One that is a map's value or a list's element is changed where it is: the struct is `[InPlace]`)
            switch (method.Name)
            {
                case "Enqueue" when queue:
                case "Push" when !queue:
                case "Dequeue" when queue:
                case "Pop" when !queue:
                case "Peek":
                case "Clear":
                    return target() + "." + method.Name + "(" + Arguments(call) + ")";
                case "Contains" when queue:
                    Use("QueueContains", QueueContainsCode);
                    return "QueueContains(" + target() + ", " + Expression(args[0].Expression) + ")";
                case "Contains":
                    return target() + ".items.Contains(" + Expression(args[0].Expression) + ")";
                case "TrimExcess":
                    return RefuseAt(call, "PCS0551", "`TrimExcess` isn't needed in simulated code. Remove it.");
            }
            return RefuseAt(call, "PCS0551", queue
                ? $"`Queue.{method.Name}` has no simulated version. Use Enqueue, Dequeue, Peek, Count, Contains, Clear or `foreach`."
                : $"`Stack.{method.Name}` has no simulated version. Use Push, Pop, Peek, Count, Contains, Clear or `foreach`.");
        }

        // ---- Statements that are loops ----

        static bool LoopsAsStatement(IMethodSymbol method, InvocationExpressionSyntax call)
        {
            var owner = method.ContainingType;
            if (IsCollection(owner, "List"))
                return method.Name is "AddRange" or "RemoveAll" or "Reverse" or "TrimExcess" or "EnsureCapacity" or "ForEach" or "CopyTo" || method.Name == "Sort" && call.ArgumentList.Arguments.Count == 0;
            if (IsCollection(owner, "HashSet"))
                return method.Name is "UnionWith" or "ExceptWith" or "TrimExcess" or "EnsureCapacity" or "RemoveWhere" or "IntersectWith" or "SymmetricExceptWith";
            if (IsCollection(owner, "Dictionary"))
                return method.Name is "TryAdd" or "TrimExcess" or "EnsureCapacity";
            return (IsQueue(owner) || IsStack(owner)) && method.Name is "TrimExcess" or "EnsureCapacity";
        }

        bool IsCollectionStatement(ExpressionSyntax e) =>
            Strip(e) is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax && model.GetSymbolInfo(call).Symbol is IMethodSymbol method
            && LoopsAsStatement(method, call) && !(code != null && IsReferenceWrite(e));

        // What a loop as a statement is refused where it is no statement of its own, or changes another entity's.
        string LoopRefused(InvocationExpressionSyntax call, IMethodSymbol method) =>
            RefuseAt(call, "PCS0551", $"`{method.Name}` must be its own statement, on a list in a field or local. To change another entity's list, call a method of its class.");

        // `list.AddRange(other);`, `list.RemoveAll(x => ...);`, `list.Reverse();`, `list.Sort();`, a set's
        // `UnionWith` and `ExceptWith`, a dictionary's `TryAdd`: written as the loop (the test) each is. False for
        // any other statement.
        bool CollectionStatement(ExpressionSyntax e, int depth)
        {
            if (!IsCollectionStatement(e))
                return false;
            var call = (InvocationExpressionSyntax)Strip(e);
            var method = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
            var receiver = ((MemberAccessExpressionSyntax)call.Expression).Expression;
            var args = call.ArgumentList.Arguments;
            // .NET's own memory, which the simulation's collections keep themselves. What it is called on and handed is
            // worked out where that may do something
            if (method.Name is "TrimExcess" or "EnsureCapacity" && Calm(receiver))
            {
                foreach (var argument in args)
                    RoomAsked(argument.Expression, depth);
                return Nothing(KeepsRoom);
            }
            if (NeedsName(receiver) || LineMoves(receiver, args))
                return Named(receiver, line => Line(depth, line), () => CollectionStatement(e, depth));
            if (!HasName(receiver))
            {
                RefuseAt(receiver, "PCS0551", $"`{method.Name}` can't run on `{Short(receiver)}` directly. Store it in a local first.");
                return true;
            }
            string on = Expression(receiver);
            switch (method.Name)
            {
                case "Sort":
                {
                    var element = ((INamedTypeSymbol)method.ContainingType).TypeArguments[0];
                    // (Text in its ordinal order, the same on every machine: Lowerer.Linq.Order.cs)
                    if (!Ordered(element) && !IsText(element))
                    {
                        RefuseAt(call, "PCS0551", $"`Sort()` needs a comparison to sort `{element.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}`: `items.Sort((a, b) => a.x.CompareTo(b.x));`");
                        return true;
                    }
                    string a = ChainName("a", call), b = ChainName("b", call);
                    Line(depth, on + ".Sort(" + a + ", " + b + ")");
                    Line(depth, "{");
                    Line(depth + 1, "return " + Precedes(a, b, element) + ";");
                    Line(depth, "}");
                    return true;
                }
                case "Reverse" when args.Count == 0:
                {
                    string i = ChainName("i", call), last = ChainName("last", call), swapped = ChainName("swapped", call);
                    Line(depth, "mut int " + last + " = " + on + ".count - 1;");
                    Line(depth, "for (int " + i + " = 0; " + i + " < " + last + "; " + i + "++)");
                    Line(depth, "{");
                    Line(depth + 1, "var " + swapped + " = " + on + "[" + i + "];");
                    Line(depth + 1, on + "[" + i + "] = " + on + "[" + last + "];");
                    Line(depth + 1, on + "[" + last + "] = " + swapped + ";");
                    Line(depth + 1, last + " -= 1;");
                    Line(depth, "}");
                    return true;
                }
                case "RemoveAll" when args.Count == 1:
                {
                    string removed = ListBlock(call, on, "RemoveAll");
                    if (removed != "default")
                        Line(depth, removed + ";");
                    return true;
                }
                case "AddRange" when args.Count == 1:
                case "UnionWith" when args.Count == 1:
                case "ExceptWith" when args.Count == 1:
                    Each(call, receiver, on, method.Name == "ExceptWith" ? "Remove" : "Add", args[0].Expression, depth);
                    return true;
                case "TryAdd" when args.Count == 2:
                {
                    var (key, value) = KeptToAdd(call, line => Line(depth, line));
                    Line(depth, "if (!" + on + ".Has(" + key + ")) " + on + "[" + key + "] = " + value + ";");
                    return true;
                }
            }
            // A list's ForEach, CopyTo and Reverse of a part, a set's RemoveWhere and IntersectWith (Lowerer.Collections.Methods.cs)
            if (!CollectionLoop(call, method, on, depth))
                LoopRefused(call, method);
            return true;
        }

        static bool Ordered(ITypeSymbol type) =>
            type != null && (type.TypeKind == TypeKind.Enum || type.SpecialType == SpecialType.System_Int32 || type.SpecialType == SpecialType.System_Int64
                || type.SpecialType == SpecialType.System_Byte || type.SpecialType == SpecialType.System_Single || type.SpecialType == SpecialType.System_Double
                || type.SpecialType == SpecialType.System_Char);

        // Every element of `other` added to (or removed from) `on`.
        void Each(InvocationExpressionSyntax call, ExpressionSyntax receiver, string on, string verb, ExpressionSyntax other, int depth)
        {
            other = Strip(other);
            var type = model.GetTypeInfo(other).Type;
            var addsTo = model.GetTypeInfo(receiver).Type;
            bool Reads(SyntaxNode e) => MayRead(e, (read, m) => Same(m.GetTypeInfo(read).Type, addsTo), model);
            bool Asks(SyntaxNode step) => EachTime(step).Any(Reads);
            // What reads the list a chain is added to reads it as C# does: with what is in it by then, and as it was where
            // the chain is worked out first, by its `.ToList()`, or by its sort for the steps up to that
            // (A `[..]` is worked out first too)
            var made = ChainOf(other, model);
            bool first = OfListed(made?.End) && HandedTo(made).Prepend(made.Source).Any(e => !Calm(e) && Reads(e));
            if (!first && made is LinqChain read && ChainLooped(read) && read.Steps.Append(read.End).Any(Asks))
            {
                int held = read.Steps.FindLastIndex(step => StepName(step, model) is var name && (IsOrder(name) || IsThen(name) || name is "Reverse" or "GroupBy"));
                bool late = read.Steps.Skip(held + 1).Any(Asks), early = read.Steps.Take(held + 1).Any(Asks);
                first = read.End != null || early && !late;
                // ...so one that is read on both sides of its sort is a list up to there, and a loop over that
                if (!first && AddRest(read, held, early, on, verb, other, depth))
                    return;
            }
            // A chain's rows go in as its loop finds them, with no list between (Lowerer.Linq.Many.cs)
            if (!first)
            {
                grown = SayCopies && made != null ? addsTo : null;
                grownAnew = verb != "Add" || made != null && !made.Steps.All(step => StepName(step, model) is "Where" or "Skip" or "SkipWhile" or "Take" or "TakeWhile" or "Distinct" or "Concat" or "Union" or "Reverse");
                bool written = ChainEach(on, verb, other, depth);
                grown = null;
                if (written)
                    return;
            }
            string source;
            // A chain that reads the list it is added to, or is sorted, is made into a list first, which is then
            // gone through (`ChainLines` says what the list costs, on the line)
            if (ChainOf(other, model) is LinqChain whole && ChainLooped(whole) && (whole.Steps.Count > 0 || RangeOf(whole.Source) != null))
            {
                string list = ChainName(verb == "Add" ? "added" : "removed", call), each = ChainName("item", call);
                var lines = ChainLinesFirst(whole, list, other, list: whole.End == null);
                if (lines == null)
                    return;
                foreach (var line in lines)
                    Line(depth, line);
                Line(depth, "foreach (var " + each + " in " + list + ") " + on + "." + verb + "(" + each + ");");
                return;
            }
            // What is listed is added, one by one, where none after the first reads what those before it are added to
            if (((other as ImplicitArrayCreationExpressionSyntax)?.Initializer ?? (other as ArrayCreationExpressionSyntax)?.Initializer) is InitializerExpressionSyntax elements
                && !elements.Expressions.Skip(1).Any(Reads))
            {
                foreach (var element in elements.Expressions)
                    Line(depth, on + "." + verb + "(" + Expression(element) + ");");
                return;
            }
            if (!(IsCollection(type, "List") || type is IArrayTypeSymbol || IsCollection(type, "HashSet")) && ChainOf(other, model) == null)
            {
                RefuseAt(other, "PCS0551", $"`{call.Expression}` takes a List, an array, a HashSet or a LINQ chain, and `{Short(other)}` is {Described(type)}. Loop over it and `{verb}` each item.");
                return;
            }
            if (IsPlace(other) && Calm(other) && !SaysName(other))
            {
                source = Expression(other);
            }
            else
            {
                // What is worked out is kept first, once
                var lines = new List<string>();
                source = ChainName(verb == "Add" ? "added" : "removed", call);
                string value = WithAhead(other, lines, () => Expression(other));
                foreach (var line in lines)
                    Line(depth, line);
                var element = type is IArrayTypeSymbol array ? array.ElementType : (type as INamedTypeSymbol)?.TypeArguments.FirstOrDefault();
                string kind = IsCollection(type, "HashSet") ? "Set<" : "List<";
                Line(depth, (element == null ? "var" : kind + TypeName(element, other) + ">") + " " + source + " = " + value + ";");
            }
            string item = ChainName("item", call);
            if (source == on && verb == "Add")
            {
                // A list added to itself: as many as it had, which a loop over it as it grows would never end
                string count = ChainName("count", call), i = ChainName("i", call);
                Line(depth, "var " + count + " = " + on + ".count;");
                Line(depth, "for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++) " + on + ".Add(" + on + "[" + i + "]);");
                return;
            }
            if (source == on)
            {
                Line(depth, on + ".Clear();");
                return;
            }
            // (Two names can be of one list: Lowerer.Sharing.cs)
            bool one = MayBeOne(type, addsTo, other);
            if (one && verb == "Add" && !IsCollection(type, "HashSet"))
            {
                string count = ChainName("count", call), i = ChainName("i", call);
                Line(depth, "int " + count + " = " + source + ".count;");
                Line(depth, "for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++) " + on + ".Add(" + source + "[" + i + "]);");
                return;
            }
            if (one && verb != "Add")
                Line(depth, "if (" + on + " == " + source + ") " + on + ".Clear();");
            Line(depth, (one && verb != "Add" ? "else " : "") + "foreach (var " + item + " in " + source + ") " + on + "." + verb + "(" + item + ");");
        }

        // What a chain's step works out for each item: its lambdas (the rest it's given is worked out once), or a query's clause.
        IEnumerable<SyntaxNode> EachTime(SyntaxNode step) => step is InvocationExpressionSyntax call
            ? call.ArgumentList.Arguments.Select(a => a.Expression).Where(e => model.GetTypeInfo(e).ConvertedType?.TypeKind == TypeKind.Delegate)
            : step == null ? Enumerable.Empty<SyntaxNode>() : new[] { step };

        // Whether working `e` out may read what `list` knows, in the game's own code it calls too.
        bool MayRead(SyntaxNode e, Func<ExpressionSyntax, CachedModel, bool> list, CachedModel m, HashSet<ISymbol> seen = null)
        {
            seen ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var node in e.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                if (list(node, m))
                    return true;
                var called = m.GetSymbolInfo(node).Symbol;
                if (called is IMethodSymbol { MethodKind: MethodKind.DelegateInvoke })
                    return true;
                if (!(called is IMethodSymbol || called is IPropertySymbol) || !seen.Add(called = ((called as IMethodSymbol)?.ReducedFrom ?? called).OriginalDefinition))
                    continue;
                if (called.DeclaringSyntaxReferences.Length > 0 && (called.IsAbstract || called.IsVirtual || called.IsOverride)
                    || called.DeclaringSyntaxReferences.Any(part => MayRead(part.GetSyntax(), list, ModelOf(part.SyntaxTree), seen)))
                    return true;
            }
            return false;
        }

        // ---- A loop whose body gives the place another list ----

        // `foreach (var foe in foes) { ...; foes = foes.Where(f => f.hp > 0).ToList(); }`: C# goes on over the list it began
        // with, which the simulation keeps in a local. False for any other loop. (One that changes its elements is DataLoop's)
        bool LoopOverOld(CommonForEachStatementSyntax fe, int depth)
        {
            if (SayCopies && fe is ForEachStatementSyntax each && LoopHeld(each, Strip(fe.Expression), depth)) // (Lowerer.Sharing.cs)
                return true;
            if (fe is ForEachStatementSyntax one && LoopCopied(one) is ExpressionSyntax copied)
            {
                HeldLoop(fe, copied, ((MemberAccessExpressionSyntax)((InvocationExpressionSyntax)copied).Expression).Expression, depth);
                return true;
            }
            // (A list the query is made into before the loop is held already: `foes.ToList()`)
            bool made = ChainOf(fe.Expression, model) is LinqChain { End: { } };
            foreach (var place in LoopStarts(fe.Expression))
            {
                if (dataTaken.ContainsKey(fe.Expression) || dataTaken.ContainsKey(Strip(fe.Expression)) || dataTaken.ContainsKey(place))
                    continue;
                // (`Foes => foes`, which is read as `foes`)
                bool property = !IsPlace(place) && IsShared(model.GetTypeInfo(place).Type) && model.GetSymbolInfo(place).Symbol is IPropertySymbol { DeclaringSyntaxReferences: { Length: > 0 } };
                var given = property ? fe.Statement.DescendantNodesAndSelf().FirstOrDefault(n => n is AssignmentExpressionSyntax or InvocationExpressionSyntax && LoopEnds(n, fe) == null && GivesAnother(n, place)) : GivenOther(fe, place);
                if (given == null)
                    continue;
                // (The old one's own elements, changed: once the place has another, they are nowhere)
                var named = LoopNames(fe).ToList();
                bool changes(ILocalSymbol each) => fe is ForEachStatementSyntax loop
                    ? IsShared(each.Type) && RowChanged(loop, place, each) || MapValue(place) is ITypeSymbol value && DataEvents(fe.Statement).Any(e => MayChangeValue(e, value, each))
                    : (IsShared(each.Type) || IsDataClass(each.Type as INamedTypeSymbol)) && DataEvents(fe.Statement).Any(e => MayChangeValue(e, each.Type, each));
                if (!SayCopies && (named.Any(each => changes(each) || property && (IsShared(each.Type) || IsDataClass(each.Type as INamedTypeSymbol))) || named.Count > 0 && !made && !property && OldChanged(fe, place, given)))
                {
                    var kind = model.GetTypeInfo(place).Type;
                    RefuseAt(given, named.Any(each => HoldsChanged(each.Type)) ? "PCS0536" : "PCS0403", $"`{Brief(given)}` gives `{place}` another {(IsCollection(kind, "Dictionary") ? "dictionary" : kind is IArrayTypeSymbol ? "array" : "list")} while `foreach` is looping over it and changing what is in it. Do that after the loop.");
                    return true;
                }
                if (made)
                    continue;
                HeldLoop(fe, place, place, depth);
                return true;
            }
            return false;
        }

        // Whether a loop's lines change what the place has as it begins, and not only what `given` puts there: an array C# goes
        // on over has the change, and a copy made before it doesn't
        bool OldChanged(CommonForEachStatementSyntax fe, ExpressionSyntax place, SyntaxNode given)
        {
            var at = KeptAt(place);
            if (at.Of == null)
                return false;
            var line = given is AssignmentExpressionSyntax set && SamePlace(set.Left, place) ? given.FirstAncestorOrSelf<StatementSyntax>() : null;
            bool before(SyntaxNode node) => line == null || line.Parent != fe.Statement || node.SpanStart < line.Span.End;
            return ChangedPlaces(fe.Statement).Any(change => ReachOf(change.Place, change.Set, at.Of) >= at.Level && before(change.Node))
                || IsKeptOutside(at.Of) && ReachAnywhere(at.Of) >= at.Level && fe.Statement.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call =>
                    model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } && before(call) && CollectionChangedIn(call, at.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)));
        }

        // Whether a loop's lines change what the place has as it begins, and not only what `given` puts there: an array C# goes
        // on over has the change, and a copy made before it doesn't
        bool OldChanged(ForEachStatementSyntax fe, ExpressionSyntax place, SyntaxNode given)
        {
            var at = KeptAt(place);
            if (at.Of == null)
                return false;
            var line = given is AssignmentExpressionSyntax set && SamePlace(set.Left, place) ? given.FirstAncestorOrSelf<StatementSyntax>() : null;
            bool before(SyntaxNode node) => line == null || line.Parent != fe.Statement || node.SpanStart < line.Span.End;
            return ChangedPlaces(fe.Statement).Any(change => ReachOf(change.Place, change.Set, at.Of) >= at.Level && before(change.Node))
                || IsKeptOutside(at.Of) && ReachAnywhere(at.Of) >= at.Level && fe.Statement.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call =>
                    model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } && before(call) && CollectionChangedIn(call, at.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)));
        }

        // The loop, over what `place`, which is as `of` is, has as it begins
        void HeldLoop(CommonForEachStatementSyntax fe, ExpressionSyntax place, ExpressionSyntax of, int depth)
        {
            string local = LoopLocal(fe);
            for (int n = 2; dataTaken.ContainsValue(local); n++) // (`foes.Concat(more)`: a list each)
                local = LoopLocal(fe) + n;
            Line(depth, "{");
            var type = model.GetTypeInfo(of).Type;
            if (place != of && !(type is IArrayTypeSymbol || IsCollection(type, "List")))
                of = place; // (`pile.ToArray()`: the array it makes, which is no Stack)
            Line(depth + 1, TypeName(model.GetTypeInfo(of).Type, of) + " " + local + " = " + (place != of && ChainOf(place, model) is LinqChain ? Copied(Expression(of)) : Expression(place)) + ";");
            dataTaken[place] = local;
            Statement(fe, depth + 1);
            dataTaken.Remove(place);
            Line(depth, "}");
        }

        // `costs.ToArray()` and `(int[])costs.Clone()` that a loop goes over: written as `costs` (ArrayCall), which they are a
        // copy of only where they are kept. Null where the loop's lines set no list and no element, and call nothing
        ExpressionSyntax LoopCopied(ForEachStatementSyntax fe)
        {
            var copied = Strip(fe.Expression);
            while (copied is CastExpressionSyntax cast)
                copied = Strip(cast.Expression);
            if (dataTaken.ContainsKey(copied) || !(copied is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToArray" or "Clone" } } } on, ArgumentList: { Arguments: { Count: 0 } } })
                || !IsPlace(Strip(on.Expression)) || !IsShared(model.GetTypeInfo(on.Expression).Type))
                return null;
            return fe.Statement.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax)
                || Writes(fe.Statement).Any(target => target.DescendantNodesAndSelf().Any(n => n is ElementAccessExpressionSyntax) || IsShared(model.GetTypeInfo(target).Type)) ? copied : null;
        }

        ExpressionSyntax LoopStart(ForEachStatementSyntax fe) => BeginsWith(fe.Expression);

        // What a loop names of each item: `foe`, or the parts of `var (id, foe)`.
        IEnumerable<ILocalSymbol> LoopNames(CommonForEachStatementSyntax fe) => fe is ForEachStatementSyntax ? new[] { model.GetDeclaredSymbol(fe) as ILocalSymbol }.Where(each => each != null)
            : ((ForEachVariableStatementSyntax)fe).Variable.DescendantNodesAndSelf().OfType<SingleVariableDesignationSyntax>().Select(part => model.GetDeclaredSymbol(part)).OfType<ILocalSymbol>();

        // The lists and dictionaries a loop goes over that C# reads once, as it starts: the one it or its query begins with
        // (`foes` of `foes.Where(...)`, `byId` of `byId.Values`), and those joined to it (`more` of `foes.Concat(more)`).
        IEnumerable<ExpressionSyntax> LoopStarts(ExpressionSyntax e)
        {
            e = Strip(e);
            yield return BeginsWith(e);
            foreach (var part in e.DescendantNodesAndSelf(at => !(at is LambdaExpressionSyntax)))
                if (part is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax } call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { ReducedFrom: { } } method && IsLinq(method))
                {
                    foreach (var argument in call.ArgumentList.Arguments)
                        if (IsShared(model.GetTypeInfo(argument.Expression).Type))
                            yield return BeginsWith(argument.Expression);
                }
                else if (part is JoinClauseSyntax join)
                    yield return BeginsWith(join.InExpression);
        }

        // The line in a loop's body that gives the place it goes over another list, where the loop goes on after it. Null for none.
        SyntaxNode GivenOther(CommonForEachStatementSyntax loop, ExpressionSyntax place) =>
            !IsPlace(place) || !IsShared(model.GetTypeInfo(place).Type) ? null : GivenAnother(place, DataEvents(loop.Statement), ofIdentity: true).FirstOrDefault(e => LoopEnds(e.Node, loop) == null)?.Node;

        // ---- Loops over a queue, a stack, a dictionary's keys and its values ----

        bool CollectionForeach(ForEachStatementSyntax fe, int depth)
        {
            var variable = model.GetDeclaredSymbol(fe);
            if (variable == null || !(CollectionLoop(fe, out string each) is string head))
                return false;
            if (each == null)
                return true;
            renamed[variable] = each;
            Embedded(head, fe.Statement, depth);
            return true;
        }

        // The `for` or `foreach` that goes over a queue, a stack or a dictionary's keys or values, and what names its
        // element there: null where it is refused. Null for a loop over anything else.
        string CollectionLoop(CommonForEachStatementSyntax fe, out string each)
        {
            each = null;
            var source = Strip(fe.Expression);
            var type = model.GetTypeInfo(source).Type;
            if (IsQueue(type) || IsStack(type))
            {
                if (!IsPlace(source) || !Calm(source))
                    return RefuseAt(source, "PCS0551", $"Store this {type.Name} in a local before looping over it.");
                string on = Expression(source), i = ChainName("i", fe);
                each = on + ".items[" + i + "]";
                // A queue from its first element, a stack from its top, as .NET goes through them
                return IsQueue(type)
                    ? "for (int " + i + " = " + on + ".head; " + i + " < " + on + ".items.count; " + i + "++)"
                    : "for (int " + i + " = " + on + ".items.count - 1; " + i + " >= 0; " + i + "--)";
            }
            if (source is MemberAccessExpressionSyntax part && model.GetSymbolInfo(part).Symbol is IPropertySymbol view && IsCollection(view.ContainingType, "Dictionary")
                && (view.Name == "Keys" || view.Name == "Values"))
            {
                string entry = ChainName("entry", fe);
                each = entry + (view.Name == "Keys" ? ".key" : ".value");
                return "foreach (var " + entry + " in " + Expression(part.Expression) + ")";
            }
            return null;
        }
    }
}
