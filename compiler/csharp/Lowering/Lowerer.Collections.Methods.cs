// .NET's collection methods past those Lowerer.Collections.cs writes: a list's ranges (GetRange, RemoveRange,
// InsertRange, Reverse of a part), LastIndexOf, CopyTo, ForEach, RemoveAll and FindIndex; a queue's and a stack's
// TryDequeue, TryPeek, TryPop and ToArray; a dictionary's keys and values as a list, Remove with the value and
// ContainsValue; a set's RemoveWhere, IntersectWith, SymmetricExceptWith, TryGetValue and comparisons; one
// collection made from another of another kind; a list's Capacity. What needs no lambda is a function of the
// simulation's written into the game once where it is used (`Use`), as QueueContains is; what takes a lambda is the
// loop it is, written where the statement stands. Where .NET throws (a range past a list's end, a queue that is
// empty), the simulation gives the part that is there, or the type's zero, and touches no memory.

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
        // ---- The functions written into the game where they are used ----

        const string ListLastIndexOfCode =
            "// .NET's List<T>.LastIndexOf: the place of the last element equal to `item`, or -1.\n" +
            "int ListLastIndexOf<T>(List<T> list, T item)\n" +
            "{\n" +
            "    for (int i = list.count - 1; i >= 0; i--)\n" +
            "    {\n" +
            "        if (list[i] == item) return i;\n" +
            "    }\n" +
            "    return -1;\n" +
            "}\n";

        const string ListIndexOfInCode =
            "// .NET's List<T>.IndexOf(item, index, count): the first place from `index`, over `count` elements, of one equal\n" +
            "// to `item`, or -1. Where .NET throws (a range past either end of the list), the part of the range in the list.\n" +
            "int ListIndexOfIn<T>(List<T> list, T item, int index, int count)\n" +
            "{\n" +
            "    mut long end = index;\n" +
            "    end += count;\n" +
            "    int from = index < 0 ? 0 : index;\n" +
            "    int to = end > list.count ? list.count : int(end);\n" +
            "    for (int i = from; i < to; i++)\n" +
            "    {\n" +
            "        if (list[i] == item) return i;\n" +
            "    }\n" +
            "    return -1;\n" +
            "}\n";

        const string ListLastIndexOfInCode =
            "// .NET's List<T>.LastIndexOf(item, index, count): the last place of one equal to `item` among `count` elements\n" +
            "// that end at `index`, or -1. Where .NET throws (a range past either end of the list), the part of the range in\n" +
            "// the list.\n" +
            "int ListLastIndexOfIn<T>(List<T> list, T item, int index, int count)\n" +
            "{\n" +
            "    mut long low = index;\n" +
            "    low -= count;\n" +
            "    low += 1;\n" +
            "    int from = index >= list.count ? list.count - 1 : index;\n" +
            "    int to = low < 0 ? 0 : int(low);\n" +
            "    for (int i = from; i >= to; i--)\n" +
            "    {\n" +
            "        if (list[i] == item) return i;\n" +
            "    }\n" +
            "    return -1;\n" +
            "}\n";

        const string ListBinarySearchCode =
            "// .NET's List<T>.BinarySearch(item), of numbers and enums: the place of one equal to `item` in a list sorted from\n" +
            "// the least, or where there is none, the place it would go as -(place) - 1. It halves as .NET does, so of several\n" +
            "// equal ones it finds the one .NET finds.\n" +
            "int ListBinarySearch<T>(List<T> list, T item)\n" +
            "{\n" +
            "    mut int low = 0;\n" +
            "    mut int high = list.count - 1;\n" +
            "    while (low <= high)\n" +
            "    {\n" +
            "        int middle = low + (high - low) / 2;\n" +
            "        if (list[middle] == item) return middle;\n" +
            "        if (list[middle] < item) low = middle + 1;\n" +
            "        else high = middle - 1;\n" +
            "    }\n" +
            "    return -low - 1;\n" +
            "}\n";

        const string ListRangeCode =
            "// .NET's List<T>.GetRange: a copy of `count` elements from `index`. Where .NET throws (a range past either end\n" +
            "// of the list), the part of the range that is in the list.\n" +
            "List<T> ListRange<T>(List<T> list, int index, int count)\n" +
            "{\n" +
            "    mut List<T> part = [];\n" +
            "    mut long end = index;\n" +
            "    end += count;\n" +
            "    int from = index < 0 ? 0 : index;\n" +
            "    int to = end > list.count ? list.count : int(end);\n" +
            "    for (int i = from; i < to; i++) part.Add(list[i]);\n" +
            "    return part;\n" +
            "}\n";

        const string ListRemoveRangeCode =
            "// .NET's List<T>.RemoveRange: `count` elements from `index` taken out, and what follows moved down once. Where\n" +
            "// .NET throws (a range past either end of the list), the part of the range that is in the list.\n" +
            "void ListRemoveRange<T>(mut List<T> list, int index, int count)\n" +
            "{\n" +
            "    mut long end = index;\n" +
            "    end += count;\n" +
            "    int from = index < 0 ? 0 : index;\n" +
            "    int to = end > list.count ? list.count : int(end);\n" +
            "    if (to <= from) return;\n" +
            "    int gone = to - from;\n" +
            "    for (int i = to; i < list.count; i++) list[i - gone] = list[i];\n" +
            "    list.Resize(list.count - gone);\n" +
            "}\n";

        const string ListInsertRangeCode =
            "// .NET's List<T>.InsertRange: `items` put in at `index` in their order, and what was there moved up once. The\n" +
            "// index is kept within the list, as `Insert` keeps it, where .NET throws.\n" +
            "void ListInsertRange<T>(mut List<T> list, int index, List<T> items)\n" +
            "{\n" +
            "    int at = index < 0 ? 0 : index > list.count ? list.count : index;\n" +
            "    int added = items.count;\n" +
            "    int old = list.count;\n" +
            "    list.Resize(old + added);\n" +
            "    for (int i = old - 1; i >= at; i--) list[i + added] = list[i];\n" +
            "    for (int k = 0; k < added; k++) list[at + k] = items[k];\n" +
            "}\n";

        const string ListReverseRangeCode =
            "// .NET's List<T>.Reverse(index, count): those elements in the other order. Where .NET throws (a range past either\n" +
            "// end of the list), the part of the range that is in the list.\n" +
            "void ListReverseRange<T>(mut List<T> list, int index, int count)\n" +
            "{\n" +
            "    mut long end = index;\n" +
            "    end += count;\n" +
            "    mut int low = index < 0 ? 0 : index;\n" +
            "    mut int high = (end > list.count ? list.count : int(end)) - 1;\n" +
            "    while (low < high)\n" +
            "    {\n" +
            "        var swapped = list[low];\n" +
            "        list[low] = list[high];\n" +
            "        list[high] = swapped;\n" +
            "        low += 1;\n" +
            "        high -= 1;\n" +
            "    }\n" +
            "}\n";

        const string QueueTryDequeueCode =
            "// .NET's Queue<T>.TryDequeue: whether there was a first element, taken out into `item` (the type's zero where\n" +
            "// there was none).\n" +
            "bool QueueTryDequeue<T>(mut Queue<T> queue, out T item)\n" +
            "{\n" +
            "    if (queue.head >= queue.items.count)\n" +
            "    {\n" +
            "        item = default;\n" +
            "        return false;\n" +
            "    }\n" +
            "    item = queue.Dequeue();\n" +
            "    return true;\n" +
            "}\n";

        const string QueueTryPeekCode =
            "// .NET's Queue<T>.TryPeek: whether there is a first element, read into `item` (the type's zero where there is none).\n" +
            "bool QueueTryPeek<T>(Queue<T> queue, out T item)\n" +
            "{\n" +
            "    if (queue.head >= queue.items.count)\n" +
            "    {\n" +
            "        item = default;\n" +
            "        return false;\n" +
            "    }\n" +
            "    item = queue.items[queue.head];\n" +
            "    return true;\n" +
            "}\n";

        const string QueueItemsCode =
            "// .NET's Queue<T>.ToArray: its elements from the first, as a list.\n" +
            "List<T> QueueItems<T>(Queue<T> queue)\n" +
            "{\n" +
            "    mut List<T> items = [];\n" +
            "    for (int i = queue.head; i < queue.items.count; i++) items.Add(queue.items[i]);\n" +
            "    return items;\n" +
            "}\n";

        const string StackTryPopCode =
            "// .NET's Stack<T>.TryPop: whether there was a top element, taken off into `item` (the type's zero where there\n" +
            "// was none).\n" +
            "bool StackTryPop<T>(mut Stack<T> stack, out T item)\n" +
            "{\n" +
            "    if (stack.items.count == 0)\n" +
            "    {\n" +
            "        item = default;\n" +
            "        return false;\n" +
            "    }\n" +
            "    item = stack.Pop();\n" +
            "    return true;\n" +
            "}\n";

        const string StackTryPeekCode =
            "// .NET's Stack<T>.TryPeek: whether there is a top element, read into `item` (the type's zero where there is none).\n" +
            "bool StackTryPeek<T>(Stack<T> stack, out T item)\n" +
            "{\n" +
            "    if (stack.items.count == 0)\n" +
            "    {\n" +
            "        item = default;\n" +
            "        return false;\n" +
            "    }\n" +
            "    item = stack.items[stack.items.count - 1];\n" +
            "    return true;\n" +
            "}\n";

        const string StackItemsCode =
            "// .NET's Stack<T>.ToArray: its elements from the top down, as a list.\n" +
            "List<T> StackItems<T>(Stack<T> stack)\n" +
            "{\n" +
            "    mut List<T> items = [];\n" +
            "    for (int i = stack.items.count - 1; i >= 0; i--) items.Add(stack.items[i]);\n" +
            "    return items;\n" +
            "}\n";

        const string MapKeysCode =
            "// .NET's Dictionary.Keys as a list (`new List<K>(map.Keys)`): in the order the keys were added.\n" +
            "List<K> MapKeys<K, V>(Map<K, V> map)\n" +
            "{\n" +
            "    mut List<K> keys = [];\n" +
            "    foreach (var entry in map) keys.Add(entry.key);\n" +
            "    return keys;\n" +
            "}\n";

        const string MapValuesCode =
            "// .NET's Dictionary.Values as a list (`new List<V>(map.Values)`): in the order their keys were added.\n" +
            "List<V> MapValues<K, V>(Map<K, V> map)\n" +
            "{\n" +
            "    mut List<V> values = [];\n" +
            "    foreach (var entry in map) values.Add(entry.value);\n" +
            "    return values;\n" +
            "}\n";

        const string MapTakeCode =
            "// .NET's Dictionary.Remove(key, out value): whether the key was there, its value given and the key taken out.\n" +
            "bool MapTake<K, V>(mut Map<K, V> map, K key, out V value)\n" +
            "{\n" +
            "    if (!map.Has(key))\n" +
            "    {\n" +
            "        value = default;\n" +
            "        return false;\n" +
            "    }\n" +
            "    value = map[key];\n" +
            "    map.Remove(key);\n" +
            "    return true;\n" +
            "}\n";

        const string MapHasValueCode =
            "// .NET's Dictionary.ContainsValue: every entry looked at.\n" +
            "bool MapHasValue<K, V>(Map<K, V> map, V value)\n" +
            "{\n" +
            "    foreach (var entry in map)\n" +
            "    {\n" +
            "        if (entry.value == value) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n";

        const string SetItemsCode =
            "// A HashSet's keys as a list (`new List<T>(set)`): in the order they were added.\n" +
            "List<T> SetItems<T>(Set<T> set)\n" +
            "{\n" +
            "    mut List<T> items = [];\n" +
            "    foreach (var key in set) items.Add(key);\n" +
            "    return items;\n" +
            "}\n";

        const string ListSetCode =
            "// A HashSet made from a list (`new HashSet<T>(list)`): each element once, in the order it is first met.\n" +
            "Set<T> ListSet<T>(List<T> list)\n" +
            "{\n" +
            "    mut Set<T> keys = [];\n" +
            "    foreach (var item in list) keys.Add(item);\n" +
            "    return keys;\n" +
            "}\n";

        const string ListAndCode =
            "// A List made from another and from what its braces list (`new List<T>(other) { a, b }`): the other's, then those.\n" +
            "List<T> ListAnd<T>(List<T> from, List<T> more)\n" +
            "{\n" +
            "    mut List<T> all = from;\n" +
            "    foreach (var item in more) all.Add(item);\n" +
            "    return all;\n" +
            "}\n";

        const string SetAndCode =
            "// A HashSet made from another and from what its braces list (`new HashSet<T>(other) { a, b }`).\n" +
            "Set<T> SetAnd<T>(Set<T> from, List<T> more)\n" +
            "{\n" +
            "    mut Set<T> all = from;\n" +
            "    foreach (var item in more) all.Add(item);\n" +
            "    return all;\n" +
            "}\n";

        const string MapAndCode =
            "// A Dictionary made from another and from what its braces list (`new Dictionary<K, V>(other) { [key] = value }`).\n" +
            "Map<K, V> MapAnd<K, V>(Map<K, V> from, Map<K, V> more)\n" +
            "{\n" +
            "    mut Map<K, V> all = from;\n" +
            "    foreach (var entry in more) all[entry.key] = entry.value;\n" +
            "    return all;\n" +
            "}\n";

        const string SetTryGetCode =
            "// .NET's HashSet.TryGetValue: whether `item` is there, and the key it equals (itself), or the type's zero.\n" +
            "bool SetTryGet<T>(Set<T> set, T item, out T actual)\n" +
            "{\n" +
            "    if (set.Has(item))\n" +
            "    {\n" +
            "        actual = item;\n" +
            "        return true;\n" +
            "    }\n" +
            "    actual = default;\n" +
            "    return false;\n" +
            "}\n";

        // A list's elements that are keys of a set, each once: a set looked up in a long list key by key would go
        // through the list for each.
        const string SetMetCode =
            "// The elements of a list that are keys of a set, each once.\n" +
            "Set<T> SetMet<T>(Set<T> set, List<T> list)\n" +
            "{\n" +
            "    mut Set<T> met = [];\n" +
            "    foreach (var item in list)\n" +
            "    {\n" +
            "        if (set.Has(item)) met.Add(item);\n" +
            "    }\n" +
            "    return met;\n" +
            "}\n";

        // The longest list looked in key by key: a longer one is gone through once (purr_perf_set_lists)
        const string LookedIn = "16";

        // A set's comparison with another collection, `other` a List or a Set, with those it is made of.
        string SetComparison(string name, bool list)
        {
            if (name is "SetEquals" or "SetIsProperSubsetOf" or "SetIsProperSupersetOf")
            {
                if (list || name != "SetIsProperSupersetOf")
                    SetComparison("SetIsSubsetOf", list);
                if (list || name == "SetIsProperSupersetOf")
                    SetComparison("SetIsSupersetOf", list);
            }
            else if (list && name == "SetIsSubsetOf")
                Use("SetMet", SetMetCode);
            Use(name + (list ? "List" : "Set"), SetComparisonCode(name, list));
            return name;
        }

        static string SetComparisonCode(string name, bool list)
        {
            string other = list ? "List<T>" : "Set<T>", has = list ? "Contains" : "Has";
            switch (name)
            {
                case "SetOverlaps":
                    return "// .NET's HashSet.Overlaps: whether a key of the set is among `other`'s.\n" +
                        $"bool SetOverlaps<T>(Set<T> set, {other} other)\n{{\n    foreach (var item in other)\n    {{\n        if (set.Has(item)) return true;\n    }}\n    return false;\n}}\n";
                // (A set has each key once, so of two the counts say most of it; a list may have one twice)
                case "SetEquals":
                    return "// .NET's HashSet.SetEquals: whether the set and `other` have the same keys.\n" +
                        $"bool SetEquals<T>(Set<T> set, {other} other)\n{{\n    return {(list ? "SetIsSupersetOf(set, other) && SetIsSubsetOf(set, other)" : "set.count == other.count && SetIsSubsetOf(set, other)")};\n}}\n";
                case "SetIsProperSubsetOf":
                    return "// .NET's HashSet.IsProperSubsetOf: whether every key of the set is among `other`'s, which has more.\n" +
                        $"bool SetIsProperSubsetOf<T>(Set<T> set, {other} other)\n{{\n    return {(list ? "SetIsSubsetOf(set, other) && !SetIsSupersetOf(set, other)" : "set.count < other.count && SetIsSubsetOf(set, other)")};\n}}\n";
                case "SetIsProperSupersetOf":
                    return "// .NET's HashSet.IsProperSupersetOf: whether every one of `other`'s is a key of the set, which has more.\n" +
                        $"bool SetIsProperSupersetOf<T>(Set<T> set, {other} other)\n{{\n    return {(list ? "SetIsSupersetOf(set, other) && !SetIsSubsetOf(set, other)" : "set.count > other.count && SetIsSupersetOf(set, other)")};\n}}\n";
                case "SetIsSubsetOf":
                    return "// .NET's HashSet.IsSubsetOf: whether every key of the set is among `other`'s.\n" +
                        $"bool SetIsSubsetOf<T>(Set<T> set, {other} other)\n{{\n    if (set.count > other.count) return false;\n{(list ? "    if (other.count > " + LookedIn + ") return SetMet(set, other).count == set.count;\n" : "")}    foreach (var key in set)\n    {{\n        if (!other.{has}(key)) return false;\n    }}\n    return true;\n}}\n";
                default:
                    return "// .NET's HashSet.IsSupersetOf: whether every one of `other`'s is a key of the set.\n" +
                        $"bool SetIsSupersetOf<T>(Set<T> set, {other} other)\n{{\n    foreach (var item in other)\n    {{\n        if (!set.Has(item)) return false;\n    }}\n    return true;\n}}\n";
            }
        }

        // ---- Calls that are values ----

        // A call of a list's, a dictionary's, a set's, a queue's or a stack's that a function written into the game
        // gives, or a refusal with why and what to write; null where Lowerer.Library.cs and Lowerer.Collections.cs
        // say what it is.
        string CollectionCall(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            var owner = method.ContainingType;
            var args = call.ArgumentList.Arguments;
            string name = method.Name;
            string arguments() => string.Join(", ", args.Select(a => Expression(a.Expression)));
            // An empty queue's Dequeue, a dictionary's Add of a key there: what C# throws on
            ThrowsHint(call, method);
            // A comparer is .NET's own (Sort, BinarySearch): said before what it is handed is read
            if (args.FirstOrDefault(a => IsComparer(model.GetTypeInfo(a.Expression).Type)) is ArgumentSyntax comparer)
                return RefuseAt(comparer, "PCS0551", name == "Sort"
                    ? "Comparers aren't supported in simulated code. Use a comparison: `list.Sort((a, b) => a.CompareTo(b));`"
                    : $"`{name}` can't take a comparer in simulated code. Remove it. Numbers and enums are ordered by value.");
            // A dictionary's Keys and Values, where they are read as they are (`map.Keys.Contains(key)`)
            if (owner.ContainingType is INamedTypeSymbol dictionary && IsCollection(dictionary, "Dictionary") && (owner.Name == "KeyCollection" || owner.Name == "ValueCollection"))
            {
                string part = owner.Name == "KeyCollection" ? "Keys" : "Values", each = owner.Name == "KeyCollection" ? "key" : "value";
                var view = ((MemberAccessExpressionSyntax)call.Expression).Expression;
                var map = Strip(view) is MemberAccessExpressionSyntax read && model.GetSymbolInfo(read).Symbol is IPropertySymbol property && property.Name == part ? read.Expression : null;
                switch (name)
                {
                    case "Contains" when map != null:
                        return Expression(map) + ".Has(" + arguments() + ")";
                    case "Contains":
                        return target() + ".Contains(" + arguments() + ")";
                    case "CopyTo":
                        return RefuseAt(call, "PCS0551", $"`CopyTo` isn't supported for a dictionary's {part}. Use `new List<...>(map.{part})`, or a loop.");
                    case "GetEnumerator":
                        return RefuseAt(call, "PCS0551", $"`GetEnumerator` isn't supported in simulated code. Use `foreach (var {each} in map.{part})`.");
                }
                return null;
            }
            if (IsCollection(owner, "List"))
            {
                switch (name)
                {
                    case "LastIndexOf" when args.Count == 1:
                        Use("ListLastIndexOf", ListLastIndexOfCode);
                        return "ListLastIndexOf(" + target() + ", " + arguments() + ")";
                    case "GetRange" when args.Count == 2:
                        Use("ListRange", ListRangeCode);
                        return "ListRange(" + target() + ", " + arguments() + ")";
                    case "RemoveRange" when args.Count == 2:
                        Use("ListRemoveRange", ListRemoveRangeCode);
                        return "ListRemoveRange(" + target() + ", " + arguments() + ")";
                    case "InsertRange" when args.Count == 2:
                    {
                        var items = model.GetTypeInfo(args[1].Expression).Type;
                        if (!IsCollection(items, "List") && !(items is IArrayTypeSymbol))
                            return RefuseAt(args[1].Expression, "PCS0551", $"`InsertRange` takes a List or an array, and `{Short(args[1].Expression)}` is {Described(items)}. Convert it with `.ToList()` first.");
                        Use("ListInsertRange", ListInsertRangeCode);
                        return "ListInsertRange(" + target() + ", " + arguments() + ")";
                    }
                    case "RemoveAll" when args.Count == 1:
                    {
                        var receiver = ((MemberAccessExpressionSyntax)call.Expression).Expression;
                        // A statement of its own that is none of CollectionStatement's (another entity's list): 3c's words
                        if (call.Parent is ExpressionStatementSyntax || !IsPlace(receiver))
                            return LoopRefused(call, method);
                        return ListBlock(call, target(), name);
                    }
                    case "FindIndex" when args.Count is >= 1 and <= 3:
                    case "FindLastIndex" when args.Count is >= 1 and <= 3:
                        return ListBlock(call, target(), name);
                    case "IndexOf" when args.Count is 2 or 3:
                    {
                        // From a place, over a count (to the list's end where none is given)
                        Use("ListIndexOfIn", ListIndexOfInCode);
                        string count = args.Count == 3 ? Expression(args[2].Expression) : null;
                        string list = target(), item = Expression(args[0].Expression), start = Expression(args[1].Expression);
                        return "ListIndexOfIn(" + list + ", " + item + ", " + start + ", " + (count ?? "2147483647") + ")";
                    }
                    case "LastIndexOf" when args.Count is 2 or 3:
                    {
                        Use("ListLastIndexOfIn", ListLastIndexOfInCode);
                        string count = args.Count == 3 ? Expression(args[2].Expression) : null;
                        string list = target(), item = Expression(args[0].Expression), start = Expression(args[1].Expression);
                        return "ListLastIndexOfIn(" + list + ", " + item + ", " + start + ", " + (count ?? "2147483647") + ")";
                    }
                    case "BinarySearch" when args.Count == 1 && Ordered(((INamedTypeSymbol)owner).TypeArguments[0]):
                        Use("ListBinarySearch", ListBinarySearchCode);
                        return "ListBinarySearch(" + target() + ", " + arguments() + ")";
                    case "BinarySearch":
                        return RefuseAt(call, "PCS0551", Ordered(((INamedTypeSymbol)owner).TypeArguments[0])
                            ? "`BinarySearch` can't take a comparer in simulated code. Use `list.BinarySearch(item)` on a list sorted by value."
                            : $"`BinarySearch` only works on numbers and enums in simulated code, not `{((INamedTypeSymbol)owner).TypeArguments[0].Name}`. Use `IndexOf`, or search a sorted list of numbers.");
                    case "AsReadOnly":
                        return RefuseAt(call, "PCS0551", "`AsReadOnly` isn't supported in simulated code. Pass the list itself.");
                    case "GetEnumerator":
                        return RefuseAt(call, "PCS0551", "`GetEnumerator` isn't supported in simulated code. Use `foreach`.");
                    case "EnsureCapacity":
                        return RefuseAt(call, "PCS0551", EnsureRefused("list"));
                    case "Slice" when args.Count == 2:
                        Use("ListRange", ListRangeCode);
                        return "ListRange(" + target() + ", " + arguments() + ")";
                    case "CopyTo":
                        return RefuseAt(call, "PCS0551", "`CopyTo` must be its own statement, `list.CopyTo(array);`, with an array or list the method can change.");
                    case "ForEach":
                        return RefuseAt(call, "PCS0551", "`ForEach` must be its own statement: `list.ForEach(item => ...);`");
                }
                return null;
            }
            if (IsCollection(owner, "Dictionary"))
            {
                switch (name)
                {
                    case "TryAdd" when args.Count == 2:
                        return AddedValue(call);
                    case "Remove" when args.Count == 2:
                        Use("MapTake", MapTakeCode);
                        return "MapTake(" + target() + ", " + string.Join(", ", args.Select(Argument)) + ")";
                    case "ContainsValue" when args.Count == 1 && ByValue(((INamedTypeSymbol)owner).TypeArguments[1]):
                        Use("MapHasValue", MapHasValueCode);
                        return "MapHasValue(" + target() + ", " + arguments() + ")";
                    case "EnsureCapacity":
                        return RefuseAt(call, "PCS0551", EnsureRefused("map"));
                    case "GetEnumerator":
                        return RefuseAt(call, "PCS0551", "`GetEnumerator` isn't supported in simulated code. Use `foreach (var entry in map)` with `entry.Key` and `entry.Value`.");
                    case "GetObjectData": case "OnDeserialization":
                        return RefuseAt(call, "PCS0551", $"`{name}` isn't supported in simulated code. Remove it. Dictionaries are saved and synced for you.");
                }
                return null;
            }
            if (IsCollection(owner, "HashSet"))
            {
                var element = ((INamedTypeSymbol)owner).TypeArguments[0];
                switch (name)
                {
                    case "RemoveWhere" when args.Count == 1:
                        return RemovedCount(call, method);
                    case "TryGetValue" when args.Count == 2:
                        Use("SetTryGet", SetTryGetCode);
                        return "SetTryGet(" + target() + ", " + string.Join(", ", args.Select(Argument)) + ")";
                    case "Overlaps" when args.Count == 1:
                    case "IsSubsetOf" when args.Count == 1:
                    case "IsSupersetOf" when args.Count == 1:
                    case "IsProperSubsetOf" when args.Count == 1:
                    case "IsProperSupersetOf" when args.Count == 1:
                    case "SetEquals" when args.Count == 1:
                    {
                        var other = args[0].Expression;
                        var otherType = model.GetTypeInfo(other).Type;
                        bool list = IsCollection(otherType, "List") || otherType is IArrayTypeSymbol;
                        if (!list && !IsCollection(otherType, "HashSet"))
                            return RefuseAt(other, "PCS0551", $"`{name}` takes a HashSet, a List or an array, and `{Short(other)}` is {Described(otherType)}. Convert it with `.ToList()` first.");
                        string set = target(), with = Expression(other);
                        return SetComparison(name == "SetEquals" ? name : "Set" + name, list) + "(" + set + ", " + with + ")";
                    }
                    case "CopyTo":
                        return RefuseAt(call, "PCS0551", "`CopyTo` isn't supported for a HashSet. Use `new List<T>(set)`, or a loop.");
                    case "EnsureCapacity":
                        return RefuseAt(call, "PCS0551", EnsureRefused("set"));
                    case "GetEnumerator":
                        return RefuseAt(call, "PCS0551", "`GetEnumerator` isn't supported in simulated code. Use `foreach`.");
                    case "GetObjectData": case "OnDeserialization":
                        return RefuseAt(call, "PCS0551", $"`{name}` isn't supported in simulated code. Remove it. Sets are saved and synced for you.");
                    case "CreateSetComparer":
                        return RefuseAt(call, "PCS0551", "`CreateSetComparer` isn't supported in simulated code. Use a number as the key instead of a set.");
                }
                return null;
            }
            if (IsQueue(owner) || IsStack(owner))
            {
                bool queue = IsQueue(owner);
                switch (name)
                {
                    case "TryDequeue" when queue:
                        Use("QueueTryDequeue", QueueTryDequeueCode);
                        return "QueueTryDequeue(" + target() + ", " + Argument(args[0]) + ")";
                    case "TryPeek" when queue:
                        Use("QueueTryPeek", QueueTryPeekCode);
                        return "QueueTryPeek(" + target() + ", " + Argument(args[0]) + ")";
                    case "TryPop" when !queue:
                        Use("StackTryPop", StackTryPopCode);
                        return "StackTryPop(" + target() + ", " + Argument(args[0]) + ")";
                    case "TryPeek":
                        Use("StackTryPeek", StackTryPeekCode);
                        return "StackTryPeek(" + target() + ", " + Argument(args[0]) + ")";
                    case "ToArray":
                        if (queue)
                        {
                            Use("QueueItems", QueueItemsCode);
                            return "QueueItems(" + target() + ")";
                        }
                        Use("StackItems", StackItemsCode);
                        return "StackItems(" + target() + ")";
                    case "CopyTo":
                        return RefuseAt(call, "PCS0551", $"`CopyTo` isn't supported for a {owner.Name}. Use `{owner.Name.ToLowerInvariant()}.ToArray()`.");
                    case "EnsureCapacity":
                        return RefuseAt(call, "PCS0551", EnsureRefused(owner.Name.ToLowerInvariant()));
                    case "GetEnumerator":
                        return RefuseAt(call, "PCS0551", "`GetEnumerator` isn't supported in simulated code. Use `foreach`.");
                }
                return null;
            }
            return null;
        }

        // Whether the simulation compares values of a type with `==`: numbers, bools, chars, enums, text, vectors and
        // references to simulated classes.
        bool ByValue(ITypeSymbol type) =>
            type != null && (Ordered(type) || type.SpecialType == SpecialType.System_Boolean || type.SpecialType == SpecialType.System_String
                || IsIdentity(type) || type is INamedTypeSymbol n && IsUnity(n) && n.TypeKind == TypeKind.Struct && n.Name.StartsWith("Vector", StringComparison.Ordinal));

        // EnsureCapacity read as a value: as a statement of its own it says nothing (Lowerer.Collections.cs)
        static string EnsureRefused(string kind) =>
            $"`EnsureCapacity` returns no value in simulated code. Write `{kind.ToLowerInvariant()}.EnsureCapacity(n);` as its own statement, and read `Count` for the size.";

        // .NET's comparers: IComparer<T>, IEqualityComparer<T>, and what implements them
        static bool IsComparer(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (Comparing(named) || named.AllInterfaces.Any(Comparing));

        static bool Comparing(INamedTypeSymbol type) =>
            type.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" && type.Name is "IComparer" or "IEqualityComparer" or "Comparer" or "EqualityComparer";

        static string Described(ITypeSymbol type) => type == null ? "not a collection" : "a " + type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);

        // ---- .NET's other collections ----

        // What to write instead of a collection type of System.Collections.Generic the simulation has none of: null for
        // any other type.
        static string CollectionTypeRefused(INamedTypeSymbol type)
        {
            if (type.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic")
                return null;
            string Argument(int at) => type.TypeArguments.Length > at ? type.TypeArguments[at].ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) : "T";
            string pair = Argument(0) + ", " + Argument(1);
            switch (type.Name)
            {
                case "LinkedList": case "LinkedListNode":
                    return $"Use a `List<{Argument(0)}>`.";
                case "SortedDictionary": case "SortedList":
                    return $"Use a `Dictionary<{pair}>`, and sort the keys when you need them in order: `var keys = new List<{Argument(0)}>(map.Keys); keys.Sort();`";
                case "SortedSet":
                    return $"Use a `HashSet<{Argument(0)}>`, and sort a copy when you need it in order: `var sorted = new List<{Argument(0)}>(set); sorted.Sort();`";
                case "PriorityQueue":
                    return $"Use a `List<{Argument(0)}>` and take the lowest with `list.OrderBy(x => ...).First()`.";
                case "KeyCollection": case "ValueCollection":
                {
                    string part = type.Name == "KeyCollection" ? "Keys" : "Values", each = type.Name == "KeyCollection" ? "key" : "value";
                    return $"A dictionary's {part} can't be stored in simulated code. Use `foreach (var {each} in map.{part})`, or copy them: `var {each}s = new List<...>(map.{part});`";
                }
                case "IEnumerable": case "ICollection": case "IList": case "IReadOnlyCollection": case "IReadOnlyList":
                    return $"Use a `List<{Argument(0)}>`, a `HashSet<{Argument(0)}>` or an array.";
                case "IDictionary": case "IReadOnlyDictionary":
                    return $"Use a `Dictionary<{pair}>`.";
                case "ISet": case "IReadOnlySet":
                    return $"Use a `HashSet<{Argument(0)}>`.";
                case "IComparer": case "IEqualityComparer": case "Comparer": case "EqualityComparer":
                    return "Use a comparison: `list.Sort((a, b) => a.x.CompareTo(b.x));`";
            }
            return null;
        }

        // ---- Members that are values ----

        // A member of a collection's, or null where Lowerer.Library.cs says what it is: a dictionary's Keys and Values
        // counted, a list's Capacity.
        string CollectionMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (owner == null)
                return null;
            // `map.Keys.Count`, `map.Values.Count`: as many as the map has entries
            if (symbol.Name == "Count" && owner.ContainingType is INamedTypeSymbol map && IsCollection(map, "Dictionary") && (owner.Name == "KeyCollection" || owner.Name == "ValueCollection"))
                return Strip(m.Expression) is MemberAccessExpressionSyntax view && model.GetSymbolInfo(view).Symbol is IPropertySymbol part && (part.Name == "Keys" || part.Name == "Values")
                    ? Expression(view.Expression) + ".count"
                    // ...and of a list of them kept in a local (`var keys = map.Keys;`)
                    : Expression(m.Expression) + ".count";
            if (symbol.Name == "Capacity" && (IsCollection(owner, "List") || IsQueue(owner) || IsStack(owner) || IsCollection(owner, "HashSet") || IsCollection(owner, "Dictionary")))
                return RefuseAt(m, "PCS0551", "`Capacity` can't be read in simulated code. Use `Count`.");
            if (symbol.Name == "Comparer" && (IsCollection(owner, "Dictionary") || IsCollection(owner, "HashSet")))
                return RefuseAt(m, "PCS0551", $"A {owner.Name}'s `Comparer` isn't available in simulated code. Remove it. Keys are compared by value.");
            if ((symbol.Name == "Keys" || symbol.Name == "Values") && IsCollection(owner, "Dictionary") && !InDictionaryView(m))
            {
                // A dictionary's keys or values as a list of their own (`var keys = map.Keys;`, an argument): in the
                // order the keys were added
                string from = Expression(m.Expression);
                if (symbol.Name == "Keys")
                {
                    Use("MapKeys", MapKeysCode);
                    return "MapKeys(" + from + ")";
                }
                Use("MapValues", MapValuesCode);
                return "MapValues(" + from + ")";
            }
            return null;
        }

        // Whether `map.Keys` is read where Lowerer.Collections.cs and Lowerer.Linq.cs take it as it is: a foreach over
        // it, a chain over it, its Count, a `new List<K>(...)` of it.
        bool InDictionaryView(MemberAccessExpressionSyntax view)
        {
            var parent = view.Parent;
            while (parent is ParenthesizedExpressionSyntax)
                parent = parent.Parent;
            if (parent is ForEachStatementSyntax fe && Strip(fe.Expression) == view)
                return true;
            if (parent is MemberAccessExpressionSyntax outer && outer.Expression == view)
                return true;
            if (parent is ArgumentSyntax a && a.Parent?.Parent is BaseObjectCreationExpressionSyntax)
                return true;
            return false;
        }

        // ---- One collection made from another ----

        // `new List<T>(set)`, `new List<K>(map.Keys)`, `new List<T>(queue)`, `new HashSet<T>(list)`: a collection made
        // from one of another kind holds what that one gives in its order. Null where Lowerer.Expressions.cs says what
        // it is (made empty, from its own kind, with a capacity).
        string CollectionFrom(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            if (args.FirstOrDefault(a => IsComparer(model.GetTypeInfo(a.Expression).Type)) is ArgumentSyntax comparer)
                return RefuseAt(comparer, "PCS0143", $"A {CollectionKind(type)} can't take a comparer in simulated code. Use `new {type.Name}<...>({(args.Count > 1 ? Short(args[0].Expression) : "")})`.");
            if (args.Count != 1)
                return null;
            var from = Strip(args[0].Expression);
            var fromType = model.GetTypeInfo(from).Type;
            if (fromType == null || fromType.SpecialType == SpecialType.System_Int32)
                return null;
            bool toList = IsCollection(type, "List"), toSet = IsCollection(type, "HashSet");
            if (!toList && !toSet)
                return null;
            // What the other gives, as a list
            string items = null;
            if (IsCollection(fromType, "List") || fromType is IArrayTypeSymbol)
                items = toList ? null : Expression(from);
            else if (IsCollection(fromType, "HashSet"))
                items = toSet ? null : SetList(from);
            else if (from is MemberAccessExpressionSyntax view && model.GetSymbolInfo(view).Symbol is IPropertySymbol part && IsCollection(part.ContainingType, "Dictionary")
                     && (part.Name == "Keys" || part.Name == "Values"))
                items = part.Name == "Keys" ? Use("MapKeys", MapKeysCode) + "(" + Expression(view.Expression) + ")" : Use("MapValues", MapValuesCode) + "(" + Expression(view.Expression) + ")";
            else if (IsQueue(fromType))
                items = Use("QueueItems", QueueItemsCode) + "(" + Expression(from) + ")";
            else if (IsStack(fromType))
                items = Use("StackItems", StackItemsCode) + "(" + Expression(from) + ")";
            else if (ChainOf(from, model) != null)
                return null;
            else
                return RefuseAt(from, "PCS0143", $"A {CollectionKind(type)} can't be made from `{Short(from)}`, which is {Described(fromType)}. Create it empty and add each item in a loop.");
            if (items == null)
                return null;
            return toSet ? Use("ListSet", ListSetCode) + HeldTypes(type, creation) + "(" + items + ")" : items;
        }

        // `new List<int>(party) { 7 }`: `from`, what the other gives, with what the braces add to it. (Purr's `[...]` lists
        // what a collection has, and a copy is all of the other's: a function puts the two together.)
        string CollectionAnd(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, string from)
        {
            if (creation.Initializer == null || creation.Initializer.Expressions.Count == 0)
                return from;
            if (inDefault) // (a constant, which calls nothing)
                return RefuseAt(creation, "PCS0143", $"A field's starting value can't copy `{Short(creation.ArgumentList.Arguments[0].Expression)}` and add to it. List every item in the braces.");
            string with = IsCollection(type, "Dictionary") ? Use("MapAnd", MapAndCode) : IsCollection(type, "HashSet") ? Use("SetAnd", SetAndCode) : Use("ListAnd", ListAndCode);
            return with + HeldTypes(type, creation) + "(" + from + ", " + CollectionOf(creation, type) + ")";
        }

        // `<int>`, `<Entity<Beast>>`, `<int, float3>`: what a collection holds, for a call whose arguments may not say it
        string HeldTypes(INamedTypeSymbol type, SyntaxNode at)
        {
            string whole = TypeName(type, at);
            return whole.Substring(whole.IndexOf('<'));
        }

        string SetList(ExpressionSyntax set)
        {
            Use("SetItems", SetItemsCode);
            return "SetItems(" + Expression(set) + ")";
        }

        // ---- Statements that are loops ----

        // The statement forms Lowerer.Collections.cs's CollectionStatement hands on: a list's ForEach and CopyTo, a
        // set's RemoveWhere, IntersectWith and SymmetricExceptWith. False for any other call.
        bool CollectionLoop(InvocationExpressionSyntax call, IMethodSymbol method, string on, int depth)
        {
            var owner = method.ContainingType;
            var args = call.ArgumentList.Arguments;
            if (IsCollection(owner, "List") && method.Name == "ForEach" && args.Count == 1)
            {
                var lambda = LambdaOf(call);
                if (lambda == null || ParameterOf(lambda, model) is not IParameterSymbol parameter)
                {
                    RefuseAt(args[0], "PCS0551", "`ForEach` needs a lambda: `list.ForEach(item => ...);`");
                    return true;
                }
                // The lambda's parameter is the loop's element, and its body the loop's: a `return` in it goes on to
                // the next element (Forms' `loopReturns`)
                string item = ChainName(parameter.Name, call, own: true);
                renamed[parameter] = item;
                Line(depth, "foreach (var " + item + " in " + on + ")");
                Line(depth, "{");
                if (lambda.Body is BlockSyntax block)
                {
                    var saved = loopReturns;
                    loopReturns = lambda;
                    try
                    {
                        Statements(block.Statements, depth + 1);
                    }
                    finally
                    {
                        loopReturns = saved;
                    }
                }
                else
                {
                    ExpressionStatement((ExpressionSyntax)lambda.Body, depth + 1);
                }
                Line(depth, "}");
                return true;
            }
            if (IsCollection(owner, "List") && method.Name == "Reverse" && args.Count == 2)
            {
                Use("ListReverseRange", ListReverseRangeCode);
                Line(depth, "ListReverseRange(" + on + ", " + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ");");
                return true;
            }
            if (IsCollection(owner, "List") && method.Name == "CopyTo")
            {
                // `CopyTo(array)`, `CopyTo(array, at)`, `CopyTo(from, array, at, count)`: each element written into its
                // place, and one past the array's end writes nothing (where .NET throws)
                ExpressionSyntax into, at = null, from = null, count = null;
                if (args.Count == 1 || args.Count == 2)
                {
                    into = args[0].Expression;
                    at = args.Count == 2 ? args[1].Expression : null;
                }
                else
                {
                    from = args[0].Expression;
                    into = args[1].Expression;
                    at = args[2].Expression;
                    count = args[3].Expression;
                }
                // An array made on the line: CollectionArguments has said to keep it in a local (PCS0015)
                if (!IsPlace(into))
                    return true;
                string i = ChainName("i", call), target = Expression(into);
                string start = from == null ? "0" : Expression(from);
                string offset = at == null ? "" : ChainName("at", call);
                if (at != null)
                    Line(depth, "var " + offset + " = " + Expression(at) + ";");
                string end = count == null ? on + ".count" : start + " + " + Expression(count);
                Line(depth, "for (int " + i + " = " + start + "; " + i + " < " + end + "; " + i + "++) " + target + "["
                    + (at == null ? i : offset + " + " + i + (from == null ? "" : " - " + start)) + "] = " + on + "[" + i + "];");
                return true;
            }
            if (IsCollection(owner, "HashSet") && method.Name == "RemoveWhere" && args.Count == 1)
            {
                RemovedWhere(call, on, null, depth);
                return true;
            }
            if (IsCollection(owner, "HashSet") && (method.Name == "IntersectWith" || method.Name == "SymmetricExceptWith") && args.Count == 1)
            {
                var other = Strip(args[0].Expression);
                var otherType = model.GetTypeInfo(other).Type;
                bool list = IsCollection(otherType, "List") || otherType is IArrayTypeSymbol;
                if (!list && !IsCollection(otherType, "HashSet") || !IsPlace(other) || !Calm(other))
                {
                    RefuseAt(other, "PCS0551", $"`{method.Name}` takes a HashSet, List or array stored in a field or local, and `{Short(other)}` is {(IsPlace(other) ? Described(otherType) : "computed here")}. Store it in a local first.");
                    return true;
                }
                string with = Expression(other);
                var element = TypeName(((INamedTypeSymbol)owner).TypeArguments[0], call);
                if (with == on)
                {
                    // A set against itself: the same keys (IntersectWith), or none left (SymmetricExceptWith)
                    if (method.Name == "SymmetricExceptWith")
                        Line(depth, on + ".Clear();");
                    return true;
                }
                if (method.Name == "IntersectWith")
                {
                    // What is in the set and not in the other is taken out, after the loop over the set
                    string gone = ChainName("gone", call), key = ChainName("key", call), shared = list ? ChainName("shared", call) : null;
                    if (list)
                    {
                        Use("SetMet", SetMetCode);
                        Line(depth, "mut Set<" + element + "> " + shared + " = [];");
                        Line(depth, "if (" + with + ".count > " + LookedIn + ") " + shared + " = SetMet(" + on + ", " + with + ");");
                    }
                    Line(depth, "mut List<" + element + "> " + gone + " = [];");
                    Line(depth, "foreach (var " + key + " in " + on + ")");
                    Line(depth, "{");
                    Line(depth + 1, "if (!" + (list ? "(" + with + ".count > " + LookedIn + " ? " + shared + ".Has(" + key + ") : " + with + ".Contains(" + key + "))" : with + ".Has(" + key + ")") + ") " + gone + ".Add(" + key + ");");
                    Line(depth, "}");
                    Line(depth, "foreach (var " + key + " in " + gone + ") " + on + ".Remove(" + key + ");");
                    return true;
                }
                // Each of the other's keys once: in the set, taken out; not in it, put in. A list's element that
                // comes again is the same key, as .NET counts it
                string each = ChainName("item", call), met = ChainName("met", call);
                if (list)
                    Line(depth, "mut Set<" + element + "> " + met + " = [];");
                Line(depth, "foreach (var " + each + " in " + with + ")");
                Line(depth, "{");
                if (list)
                    Line(depth + 1, "if (!" + met + ".Add(" + each + ")) continue;");
                Line(depth + 1, "if (" + on + ".Has(" + each + ")) " + on + ".Remove(" + each + ");");
                Line(depth + 1, "else " + on + ".Add(" + each + ");");
                Line(depth, "}");
                return true;
            }
            return false;
        }

        // `set.RemoveWhere(x => ...)`: the keys that pass are found, then taken out; `count`, where given, is the
        // local the number taken out goes into.
        void RemovedWhere(InvocationExpressionSyntax call, string on, string count, int depth)
        {
            var lambda = LambdaOf(call);
            if (!ChainLambda(call, lambda))
                return;
            var owner = ((IMethodSymbol)model.GetSymbolInfo(call).Symbol).ContainingType;
            string element = TypeName(((INamedTypeSymbol)owner).TypeArguments[0], call);
            string gone = ChainName("gone", call), key = ChainName("key", call);
            renamed[ParameterOf(lambda, model)] = key;
            string test = Expression(LambdaBody(lambda));
            Line(depth, "mut List<" + element + "> " + gone + " = [];");
            Line(depth, "foreach (var " + key + " in " + on + ")");
            Line(depth, "{");
            Line(depth + 1, "if (" + test + ") " + gone + ".Add(" + key + ");");
            Line(depth, "}");
            Line(depth, "foreach (var " + key + " in " + gone + ") " + on + ".Remove(" + key + ");");
            if (count != null)
                Line(depth, count + gone + ".count;");
        }

        // The lambda a `ForEach` hands its block from, while the block is written: a `return` in it is the loop's
        // `continue` (Lowerer.Statements.cs).
        LambdaExpressionSyntax loopReturns;

        // Whether a `return;` is a ForEach lambda's, which goes on to the loop's next element.
        bool IsLoopReturn(StatementSyntax s) =>
            loopReturns != null && s is ReturnStatementSyntax r && r.Expression == null
            && r.Ancestors().FirstOrDefault(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax) == loopReturns;

        // A `return;` of a ForEach's lambda, written as the loop's `continue`; false for any other return. Inside a
        // loop of the lambda's own, a `continue` would go on in that loop.
        bool LoopReturn(ReturnStatementSyntax r, int depth)
        {
            if (!IsLoopReturn(r))
                return false;
            if (r.Ancestors().TakeWhile(a => a != loopReturns).Any(a => a is ForStatementSyntax || a is CommonForEachStatementSyntax || a is WhileStatementSyntax || a is DoStatementSyntax || a is SwitchStatementSyntax))
            {
                RefuseAt(r, "PCS0551", "`return` can't leave a `ForEach` lambda from inside an inner loop. Use `foreach`, and leave the inner loop with a `bool` and `break`.");
                return true;
            }
            Line(depth, "continue;");
            return true;
        }

        // ---- What Purr's list does with a block ----

        // `list.RemoveAll(x => ...)`, `list.FindIndex(x => ...)`, `FindIndex(start, x => ...)`, `FindIndex(start, count, x => ...)`
        // and FindLastIndex's, which go from `start` down: Purr's list has each with a block, the loop a person would write,
        // where it stands in the line. Where .NET throws (a place before the list's start
        // or past its end), the part of the range in the list.
        string ListBlock(InvocationExpressionSyntax call, string on, string name)
        {
            var args = call.ArgumentList.Arguments;
            var lambda = args.Count >= 1 ? Strip(args[args.Count - 1].Expression) as LambdaExpressionSyntax : null;
            if (!ChainLambda(call, lambda))
                return "default";
            var row = ParameterOf(lambda, model);
            string from = args.Count >= 2 ? ", from: " + Expression(args[0].Expression) : "", count = args.Count == 3 ? ", count: " + Expression(args[1].Expression) : "";
            string one = renamed[row] = ChainName(row.Name, call, own: true);
            return on + "." + name + "(" + one + from + count + ") { return " + Expression(LambdaBody(lambda)) + "; }";
        }

        // ---- A loop's count, a TryAdd, as a value ----

        // `int gone = set.RemoveWhere(x => ...);`, `if (set.RemoveWhere(...) > 0)`, `return set.RemoveWhere(...)`: the
        // loop is written before the line, as a chain's is (Lowerer.Linq.cs, `ahead`), and the line reads how many it
        // took out. Only where the call is the first thing the line works out (FirstOnLine).
        string RemovedCount(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ((MemberAccessExpressionSyntax)call.Expression).Expression;
            // A statement of its own that is none of CollectionStatement's (another entity's list): 3c's words
            if (call.Parent is ExpressionStatementSyntax)
                return LoopRefused(call, method);
            if (!FirstOnLine(call, receiver) || !IsPlace(receiver) || !Calm(receiver))
                return RefuseAt(call, "PCS0551", $"`{method.Name}` must come first in its line, on a {CollectionKind(method.ContainingType)} in a field or local. Write `int gone = {Short(call)};` on the line before, then use `gone`.");
            string on = Expression(receiver), before = ChainName("before", call);
            if (aheadMade.Contains(call))
                return before + " - " + on + ".count";
            aheadMade.Add(call);
            var lines = LinesOf(() =>
            {
                Line(0, "var " + before + " = " + on + ".count;");
                CollectionStatement(call, 0);
            });
            ahead.AddRange(lines);
            return before + " - " + on + ".count";
        }

        // `bool added = map.TryAdd(key, value);`, `if (!seen.TryAdd(id, at)) continue;`: whether the key was new,
        // worked out before the line, where the value is put in.
        string AddedValue(InvocationExpressionSyntax call)
        {
            var receiver = ((MemberAccessExpressionSyntax)call.Expression).Expression;
            if (!FirstOnLine(call, receiver) || !IsPlace(receiver) || !Calm(receiver))
                return RefuseAt(call, "PCS0551", "`TryAdd` must come first in its line, on a dictionary in a field or local. Write `bool added = map.TryAdd(key, value);` on the line before, then use `added`.");
            string added = ChainName("added", call);
            if (aheadMade.Contains(call))
                return added;
            aheadMade.Add(call);
            string on = Expression(receiver);
            var lines = new List<string>();
            var (key, value) = KeptToAdd(call, lines.Add);
            lines.Add("bool " + added + " = !" + on + ".Has(" + key + ");");
            lines.Add("if (" + added + ") " + on + "[" + key + "] = " + value + ";");
            ahead.AddRange(lines);
            return added;
        }

        // The key and the value of a `TryAdd`, each worked out once and in C#'s order, whether or not the key is new
        (string Key, string Value) KeptToAdd(InvocationExpressionSyntax call, Action<string> line)
        {
            ExpressionSyntax key = call.ArgumentList.Arguments[0].Expression, value = call.ArgumentList.Arguments[1].Expression;
            string Kept(ExpressionSyntax e, string wanted, bool calm)
            {
                if (calm)
                    return Expression(e);
                string name = ChainName(wanted, call);
                line("var " + name + " = " + Expression(e) + ";");
                return name;
            }
            string first = Kept(key, "key", Calm(key) && (IsSteady(key) || Calm(value)));
            return (first, Kept(value, "value", Calm(value)));
        }

        // The lines `write` writes, as text at no depth: what goes before a line (`ahead`).
        List<string> LinesOf(Action write)
        {
            var outer = capture;
            capture = new List<Captured>();
            List<Captured> lines;
            try
            {
                write();
            }
            finally
            {
                lines = capture;
                capture = outer;
            }
            return lines.Select(line => new string(' ', 4 * line.Depth) + line.Text).ToList();
        }

        // Whether `call` is the first thing its line works out, and runs whenever the line does: nothing before it on
        // the line calls anything or names what it changes, and no `&&`, `||`, `?:`, `??` or `?.` decides whether it
        // runs. What it does, written before the line, then happens where C# does it.
        bool FirstOnLine(InvocationExpressionSyntax call, ExpressionSyntax receiver)
        {
            if (ahead == null || aheadIn == null || call.Ancestors().TakeWhile(a => a != aheadIn).Any(a => a is AnonymousFunctionExpressionSyntax))
                return false;
            var guards = Guards(call, aheadIn);
            if (guards == null || guards.Count > 0)
                return false;
            var changed = model.GetSymbolInfo(receiver is MemberAccessExpressionSyntax field ? field.Name : receiver).Symbol;
            foreach (var node in aheadIn.DescendantNodesAndSelf())
            {
                if (node.Span.End > call.SpanStart)
                    continue;
                if (node is InvocationExpressionSyntax || node is BaseObjectCreationExpressionSyntax)
                    return false;
                if (node is SimpleNameSyntax name && Same(model.GetSymbolInfo(name).Symbol, changed))
                    return false;
            }
            return true;
        }

        // ---- A local that is one of two places ----

        // `List<int> pick = n > 2 ? xs : ys;` (or `a ?? b`, a switch's arms) is that list itself in C#: a change
        // through `pick` changes `xs` or `ys`, and a change of `xs` is seen through `pick`. A local of the simulation's
        // that is given one of two places is a copy (a list is kept in one place; a local given one place alone is a
        // name for it, Lowerer.Statements.cs), so each is refused where it would differ. True where it is refused.
        bool ChosenCollection(ExpressionSyntax value, ILocalSymbol local, SyntaxNode at)
        {
            if (value == null || !IsShared(local.Type))
                return false;
            var places = ChosenPlaces(Strip(value)).ToList();
            if (places.Count == 0)
                return false;
            var scope = at.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
            if (scope == null)
                return false;
            string name = local.Name, kind = CollectionKind(local.Type);
            string which = string.Join(places.Count == 2 ? " or " : ", ", places.Select(p => "`" + p + "`"));
            // Changed through the local
            var through = CollectionChanges(scope, local).FirstOrDefault(change => change.SpanStart >= at.Span.End);
            if (through != null)
            {
                string fix = "";
                if (Strip(value) is ConditionalExpressionSyntax chosen && IsPlace(Strip(chosen.WhenTrue)) && IsPlace(Strip(chosen.WhenFalse))
                    && through.Parent is ExpressionStatementSyntax line && CollectionChanges(scope, local).Count(change => change.SpanStart >= at.Span.End) == 1)
                {
                    // The line with each name of the local written as the place
                    string Each(ExpressionSyntax place)
                    {
                        string text = line.ToString().Trim();
                        int start = line.SpanStart + (line.ToString().Length - line.ToString().TrimStart().Length);
                        foreach (var id in line.Under<IdentifierNameSyntax>().Where(id => Same(model.GetSymbolInfo(id).Symbol, local)).OrderByDescending(id => id.SpanStart))
                            text = text.Substring(0, id.SpanStart - start) + place.ToString().Trim() + text.Substring(id.Span.End - start);
                        return text;
                    }
                    fix = $" Change the original instead: `if ({chosen.Condition}) {Each(Strip(chosen.WhenTrue))} else {Each(Strip(chosen.WhenFalse))}`";
                }
                // A method handed the list changes the caller's, as in C# (CollectionParameterChanged)
                string each = Strip(value) is ConditionalExpressionSyntax two && IsPlace(Strip(two.WhenTrue)) && IsPlace(Strip(two.WhenFalse))
                    ? $"if ({two.Condition}) Fill({Strip(two.WhenTrue)}); else Fill({Strip(two.WhenFalse)});"
                    : "if (...) Fill(a); else Fill(b);";
                RefuseAt(at, "PCS0403", $"`{name}` is a copy of {which}, so this change is lost.{(fix.Length > 0 ? fix : PutThereFirst(value, name) is string there ? " " + there : $" Pass the original to a method that changes it: `{each}`")}");
                return true;
            }
            // A place it may be, changed while the local is still read after
            foreach (var place in places)
            {
                if (ChangedIn(scope, at, KeptAt(place), scope.Under<IdentifierNameSyntax>().Where(id => id.SpanStart > at.Span.End && Same(model.GetSymbolInfo(id).Symbol, local)).ToList()) == null)
                    continue;
                RefuseAt(at, "PCS0403", $"`{name}` is a copy of {which}, so it misses the change to `{place}`. Assign `{name}` after that change.");
                return true;
            }
            return false;
        }

        // The places a value is one of: each arm of a `?:`, a `??` or a switch that names a place.
        IEnumerable<ExpressionSyntax> ChosenPlaces(ExpressionSyntax value)
        {
            switch (value)
            {
                case ConditionalExpressionSyntax c:
                    return Arm(c.WhenTrue).Concat(Arm(c.WhenFalse));
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression):
                    return Arm(b.Left).Concat(Arm(b.Right));
                case SwitchExpressionSyntax sw:
                    return sw.Arms.SelectMany(arm => Arm(arm.Expression));
            }
            return Enumerable.Empty<ExpressionSyntax>();
            IEnumerable<ExpressionSyntax> Arm(ExpressionSyntax arm)
            {
                arm = Strip(arm);
                if (arm is ConditionalExpressionSyntax || arm is SwitchExpressionSyntax || arm is BinaryExpressionSyntax inner && inner.IsKind(SyntaxKind.CoalesceExpression))
                    return ChosenPlaces(arm);
                return IsPlace(arm) ? new[] { arm } : Enumerable.Empty<ExpressionSyntax>();
            }
        }

        // What changes the collection `symbol` names in `scope`: a call that changes it, an element or a member of it
        // written, the collection handed as `ref` or `out`. Assigning the name itself (`pick = other;`) changes none.
        IEnumerable<SyntaxNode> CollectionChanges(SyntaxNode scope, ISymbol symbol)
        {
            foreach (var node in scope.DescendantNodes())
            {
                switch (node)
                {
                    case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax access && model.GetSymbolInfo(call).Symbol is IMethodSymbol m
                                                             && Changes(m, access.Expression) && Names(access.Expression, symbol):
                        yield return call;
                        break;
                    case AssignmentExpressionSyntax a when !(Strip(a.Left) is IdentifierNameSyntax || Strip(a.Left) is MemberAccessExpressionSyntax whole && Same(model.GetSymbolInfo(whole).Symbol, symbol))
                                                           && Names(a.Left, symbol):
                        yield return a;
                        break;
                    case PrefixUnaryExpressionSyntax u when (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression)) && !(Strip(u.Operand) is IdentifierNameSyntax) && Names(u.Operand, symbol):
                    case PostfixUnaryExpressionSyntax p when (p.IsKind(SyntaxKind.PostIncrementExpression) || p.IsKind(SyntaxKind.PostDecrementExpression)) && !(Strip(p.Operand) is IdentifierNameSyntax) && Names(p.Operand, symbol):
                        yield return node;
                        break;
                    case ArgumentSyntax arg when (arg.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || arg.RefKindKeyword.IsKind(SyntaxKind.OutKeyword)) && Names(arg.Expression, symbol):
                        yield return arg;
                        break;
                }
            }
        }

        // Whether a place is `symbol`, or reached through it (`pick[0]`, `pick.Count`).
        bool Names(ExpressionSyntax e, ISymbol symbol)
        {
            for (e = Strip(e); e != null;)
            {
                switch (e)
                {
                    case IdentifierNameSyntax id:
                        return Same(model.GetSymbolInfo(id).Symbol, symbol);
                    case MemberAccessExpressionSyntax m:
                        if (Same(model.GetSymbolInfo(m).Symbol, symbol))
                            return true;
                        e = Strip(m.Expression);
                        continue;
                    case ElementAccessExpressionSyntax element:
                        e = Strip(element.Expression);
                        continue;
                    default:
                        return false;
                }
            }
            return false;
        }

        // ---- A collection a method changes through its parameter ----

        // A list, a map, a set, a queue, a stack or an array a method of the game's changes through its parameter (a
        // call that changes it, an element written, itself handed on to a method that changes it) is the caller's own
        // in C#: the parameter is `mut`, the caller's variable, and the change is the caller's as in C#. Given
        // another collection (`into = new List<int>();`) it is PCS0015's, as before.
        readonly Dictionary<ISymbol, bool> collectionParameters = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        bool CollectionParameterChanged(IParameterSymbol parameter)
        {
            if (parameter == null || parameter.RefKind != RefKind.None || !IsShared(parameter.Type))
                return false;
            parameter = parameter.OriginalDefinition;
            if (collectionParameters.TryGetValue(parameter, out var known))
                return known;
            collectionParameters[parameter] = false;
            if (!(parameter.ContainingSymbol is IMethodSymbol owner) || !(ChangingBody(owner) is SyntaxNode syntax))
                return false;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                // (By a name for an element too: `foreach (var unit in all) unit.hp--;`, Lowerer.Data.Changed.cs)
                bool through(ExpressionSyntax at) => Same((model.GetSymbolInfo(Root(at)).Symbol as IParameterSymbol)?.OriginalDefinition, parameter) || Same(RootOf(at)?.OriginalDefinition, parameter);
                bool changed = Writes(syntax).Any(target => (!(Strip(target) is IdentifierNameSyntax) || IsHanded(target)) && through(target))
                    || syntax.Under<InvocationExpressionSyntax>().Any(call => call.Expression is MemberAccessExpressionSyntax on
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, on.Expression) && through(on.Expression));
                return collectionParameters[parameter] = changed;
            }
            finally
            {
                model = saved;
            }
        }

        // An argument whose collection the call changes: one handed to a parameter of the game's that changes it, the
        // array a list's CopyTo writes into.
        bool CollectionArgumentChanged(ArgumentSyntax argument)
        {
            if (!argument.RefKindKeyword.IsKind(SyntaxKind.None) || !(argument.Parent?.Parent is InvocationExpressionSyntax call))
                return false;
            // (Asked of any tree's code, as the facts ask it: read with the argument's own model)
            var saved = model;
            model = ModelOf(argument);
            try
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    return false;
                var args = call.ArgumentList.Arguments;
                if (method.Name == "CopyTo" && IsCollection(method.ContainingType, "List"))
                    return args.IndexOf(argument) == (args.Count == 4 ? 1 : 0);
                // The array `Array.Sort` sorts where it is (Lowerer.Linq.Compare.cs)
                if (method.Name == "Sort" && method.IsStatic && method.ContainingType?.SpecialType == SpecialType.System_Array)
                    return args.IndexOf(argument) == 0;
                if (IsWholeArrayCall(method))
                    return args.IndexOf(argument) == WholeArrayChanged(method, args.Count);
                // The array or the list Unity's 2D GetContacts fills (Unity.Physics2D.Touches)
                if (ParameterOf(argument) is IParameterSymbol filled && Fills2D(method, method.Parameters.IndexOf(filled)))
                    return true;
                if (CodeArgumentChanged(argument))
                    return true;
                if (!IsShared(model.GetTypeInfo(argument.Expression).Type) || (method.ReducedFrom ?? method).DeclaringSyntaxReferences.Length == 0 || IsSpread(argument, method, model))
                    return false;
                return CollectionParameterChanged(ParameterOf(argument));
            }
            finally
            {
                model = saved;
            }
        }

        // A collection handed to a method that changes it, where the call's argument names no place (`Fill(new
        // List<int>())`): the method changes the caller's variable, and there is none. Or where the place is in an
        // element of a list or a dictionary's value (`Fill(byKey[1])`, `Fill(slots[0].items)`), which the simulation
        // changes by taking it out and putting it back, as purrc says of a `mut` argument.
        void CollectionArguments(SyntaxNode body)
        {
            SpreadArguments(body); // (Lowerer.Params.cs)
            foreach (var call in body.Under<InvocationExpressionSyntax>())
                HandedBefore(call);
            foreach (var argument in body.Under<ArgumentSyntax>())
            {
                if (!argument.RefKindKeyword.IsKind(SyntaxKind.None) || !CollectionArgumentChanged(argument))
                    continue;
                var call = (InvocationExpressionSyntax)argument.Parent.Parent;
                var handed = Strip(argument.Expression);
                // (`var tags = slots[0].tags; Fill(tags);`: the place it names)
                while (handed is IdentifierNameSyntax && model.GetSymbolInfo(handed).Symbol is ILocalSymbol by && !Reassigned(by) && NamesPlace(by) is ExpressionSyntax under)
                    handed = under;
                var type = model.GetTypeInfo(argument.Expression).Type;
                // The list picked for the call holds copies, which the method would change
                if (!IsPlace(handed) && !IsMade(handed) && handed is InvocationExpressionSyntax && !MakesNew(handed) && HandedChanges(argument.Expression).FirstOrDefault() is INamedTypeSymbol lost)
                    RefuseAt(argument, "PCS0536", $"`{Short(call.Expression)}` changes the `{lost.Name}` objects it's given, and `{Short(handed)}` makes copies of them in simulated code. Pass the stored list, or change each here: `foreach (var item in {Short(handed is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToList" or "ToArray" } } } listed } ? listed.Expression : handed)}) ...`.");
                else if (!IsPlace(handed))
                    RefuseAt(argument, "PCS0015", $"`{Short(call.Expression)}` changes this {CollectionKind(type)}, so store it in a local first: `var made = {Short(argument.Expression)};`");
                // (Not taken out for the developer: the list is copied twice. Of an element by
                // a name for it too: `foreach (var squad in squads) HealAll(squad.units);`)
                // (Two lists of the class's objects can't be kept, so no copy to put back)
                else if (IsInElement(handed) && DataIn(type).Any())
                    RefuseAt(argument, "PCS0015", $"`{Short(call.Expression)}` can't change `{handed}` in place, because it's inside another collection. Loop over it here: `foreach (var item in {handed}) ...`"
                        + (handed is MemberAccessExpressionSyntax held && IsDataClass(model.GetTypeInfo(held.Expression).Type) ? $", or pass `{held.Expression}` to `{Short(call.Expression)}`, and change its `{held.Name}` there." : "."));
                else if (IsInElement(handed))
                    RefuseAt(argument, "PCS0015", $"`{Short(call.Expression)}` can't change `{handed}` in place, because it's inside another collection. Change a copy and put it back: {PutBack(call, argument, handed, InElement(handed), type)}");
            }
        }

        // `Sum(pile.cards, pile.Draw())`: the list is C#'s own object, which `Draw` adds to before `Sum` runs. The simulation
        // hands `Sum` the list as it is where it's named, so the line is refused, with the call to make first.
        void HandedBefore(InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Count == 0 || !arguments.Any(a => a.Expression.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax))
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || (method.ReducedFrom ?? method).DeclaringSyntaxReferences.Length == 0)
                return;
            // What it is handed, in the order written: an extension's `pile.cards.Sum(...)` first
            var handed = arguments.Where(a => a.RefKindKeyword.IsKind(SyntaxKind.None) && !CollectionArgumentChanged(a)).Select(a => a.Expression).ToList();
            if (method.ReducedFrom is IMethodSymbol extended && call.Expression is MemberAccessExpressionSyntax on && !CollectionParameterChanged(extended.Parameters[0]))
                handed.Insert(0, on.Expression);
            // (...and copies of the game's objects, one of which what is worked out after them changes)
            foreach (var copies in handed)
                if (PickedOf(model.GetTypeInfo(copies).Type) is INamedTypeSymbol data && (!IsMade(copies) || CopiesList(Strip(copies)))
                    && arguments.FirstOrDefault(a => a.SpanStart > copies.SpanStart && DataEvents(a).Any(e => MayChange(e, data))) is ArgumentSyntax changing)
                {
                    RefuseAt(changing, "PCS0528", $"`{Short(changing.Expression)}` can change the `{data.Name}` objects in `{Short(copies)}`, and `{NameSaid(method)}` would get them from before that. Put it on its own line first: `var kept = {Short(changing.Expression)};`, and pass `kept`.");
                    return;
                }
            foreach (var place in handed)
            {
                if (!IsShared(model.GetTypeInfo(place).Type) || !IsPlace(Strip(place)) || !(model.GetSymbolInfo(Strip(place)).Symbol is ISymbol named))
                    continue;
                foreach (var later in arguments.Where(a => a.SpanStart > place.SpanStart))
                    if (CollectionChangedIn(later.Expression, named, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                    {
                        RefuseAt(later, "PCS0528", $"`{Short(later.Expression)}` changes `{place}`, and `{NameSaid(method)}` would get the {CollectionKind(model.GetTypeInfo(place).Type)} from before that. Put it on its own line first: `var kept = {Short(later.Expression)};`, and pass `kept`.");
                        return;
                    }
            }
        }

        // Whether code changes the collection `named` holds, itself or in a method it calls (a local's is in the code's own reach)
        bool CollectionChangedIn(SyntaxNode scope, ISymbol named, HashSet<ISymbol> seen)
        {
            var saved = model;
            model = ModelOf(scope);
            try
            {
                if (CollectionChanges(scope, named).Any()
                    || scope.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(c => c.Expression is MemberAccessExpressionSyntax on && Names(on.Expression, named) && model.GetSymbolInfo(c).Symbol is IMethodSymbol m && Changes(m, on.Expression)
                        || c.ArgumentList.Arguments.Any(a => Names(a.Expression, named) && CollectionArgumentChanged(a))))
                    return true;
                if (!(named is IFieldSymbol || named is IPropertySymbol))
                    return false;
                foreach (var c in scope.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().ToList())
                {
                    if (!(model.GetSymbolInfo(c).Symbol is IMethodSymbol called))
                        continue;
                    called = (called.ReducedFrom ?? called).OriginalDefinition;
                    var runs = new List<IMethodSymbol> { called };
                    if (Inherits && Overridable(called) && IsIdentity(called.ContainingType))
                        runs.AddRange(Overriders(called, called.ContainingType).Select(under => Resolve(under, called)));
                    foreach (var each in runs.Where(seen.Add))
                        if (each.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax && CollectionChangedIn(syntax, named, seen))
                            return true;
                }
                return false;
            }
            finally
            {
                model = saved;
            }
        }

        // Whether a place is in an element of a collection, by the element or by a name for it: `squads[0].units`,
        // `squad.units` of a loop's squad, or of one a search found.
        bool IsInElement(ExpressionSyntax place)
        {
            for (int guard = 0; guard < 16; guard++)
            {
                if (InElement(place) != null)
                    return true;
                if (!(model.GetSymbolInfo(Chain(place).Last()).Symbol is ILocalSymbol local) || !IsDataClass(local.Type) && !IsShared(local.Type))
                    return false;
                if (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax || FoundList(local, model) != null)
                    return true;
                if (!(NamesPlace(local) is ExpressionSyntax named))
                    return false;
                place = named;
            }
            return false;
        }

        // The element a place is in, nearest the place: `byKey[1]` of itself, `slots[0]` of `slots[0].items`.
        static ElementAccessExpressionSyntax InElement(ExpressionSyntax place)
        {
            for (var e = place; e != null;)
            {
                switch (e)
                {
                    case ElementAccessExpressionSyntax element:
                        return element;
                    case MemberAccessExpressionSyntax member:
                        e = Strip(member.Expression);
                        break;
                    default:
                        return null;
                }
            }
            return null;
        }

        // What to write for a collection in an element handed to a method that changes it: the copy, the call handed
        // the copy, and the copy put back where it was.
        string PutBack(InvocationExpressionSyntax call, ArgumentSyntax argument, ExpressionSyntax handed, ElementAccessExpressionSyntax element, ITypeSymbol type)
        {
            string Handing(string local)
            {
                int from = argument.SpanStart - call.SpanStart;
                return call.ToString().Substring(0, from) + local + call.ToString().Substring(from + argument.Span.Length) + ";";
            }
            // A field of a struct the element is: the struct taken out, its field handed, and the struct put back
            if (handed is MemberAccessExpressionSyntax field && field.Expression == element && model.GetTypeInfo(element).Type is ITypeSymbol whole && whole.TypeKind == TypeKind.Struct)
            {
                string taken = whole.Name.Length > 0 ? char.ToLowerInvariant(whole.Name[0]) + whole.Name.Substring(1) : "taken";
                return $"`var {taken} = {element}; {Handing(taken + "." + field.Name.Identifier.ValueText)} {element} = {taken};`";
            }
            // The element itself (a dictionary's value, a list in a list), copied, since a local given it names it
            string local = handed is MemberAccessExpressionSyntax named ? named.Name.Identifier.ValueText : CollectionKind(type);
            return $"`var {local} = {CopyOf(type, handed.ToString())}; {Handing(local)} {handed} = {local};`";
        }

        // A struct copied out of a place (`var s = slots[0];`) whose list is handed to a method that changes it: C#
        // changes the place's list too, the simulation the copy's (PCS0401, as for `s.items.Add(3)`).
        void CopyHanded(VariableDeclaratorSyntax v, ILocalSymbol local, SyntaxNode scope)
        {
            string name = v.Identifier.ValueText, from = v.Initializer.Value.ToString().Trim();
            foreach (var argument in scope.Under<ArgumentSyntax>())
            {
                if (!(Strip(argument.Expression) is MemberAccessExpressionSyntax field && field.Expression is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local)
                    && model.GetSymbolInfo(field).Symbol is IFieldSymbol listField && IsShared(listField.Type) && CollectionArgumentChanged(argument)))
                    continue;
                if (PutBackNext(argument.Parent.Parent, v, local))
                    continue;
                Report(argument, "PCS0401", $"`{name}` is a copy of {Describe(v.Initializer.Value)}, so this changes only the copy's `{field.Name}`. Write it back on the next line: `{from} = {name};`");
            }
        }

        // Put back on the next line (`slots[0] = slot;`): the place is the copy again before anything reads it
        bool PutBackNext(SyntaxNode change, VariableDeclaratorSyntax v, ILocalSymbol local)
        {
            if (!(change.Parent is ExpressionStatementSyntax line) || !(line.Parent is BlockSyntax block))
                return false;
            int at = block.Statements.IndexOf(line);
            return at + 1 < block.Statements.Count && block.Statements[at + 1] is ExpressionStatementSyntax next && next.Expression is AssignmentExpressionSyntax back
                && back.IsKind(SyntaxKind.SimpleAssignmentExpression) && back.Left.ToString().Trim() == v.Initializer.Value.ToString().Trim() && Strip(back.Right) is IdentifierNameSyntax again
                && Same(model.GetSymbolInfo(again).Symbol, local);
        }

        // ---- Where C# throws ----

        // A hint (PCS0918), once a method for each kind, on the line where C# throws and the simulation goes on, by
        // the language's rule: a missing key reads the value's zero, an empty queue's or stack's Dequeue, Pop and
        // Peek give the type's zero, a dictionary's Add of a key that is there replaces its value, and a collection
        // changed while a foreach goes through it goes on (what is added is reached). No memory is touched in any of
        // them. Not where the method asks first (the same collection's Count, ContainsKey, TryGetValue...).
        readonly HashSet<(SyntaxNode, string)> throwsHinted = new HashSet<(SyntaxNode, string)>();

        void ThrowsHint(ExpressionSyntax at, IMethodSymbol method = null)
        {
            ExpressionSyntax receiver;
            string kind, message;
            string[] asks;
            if (at is ElementAccessExpressionSyntax element)
            {
                if (!IsCollection(model.GetTypeInfo(element.Expression).Type, "Dictionary")
                    || element.Parent is AssignmentExpressionSyntax set && set.Left == element && set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    return;
                // A queue or a stack changed where it is (`available[key].Enqueue(obj)`): the key is added, no zero read
                if (element.Parent is MemberAccessExpressionSyntax held && held.Expression == element && held.Parent is InvocationExpressionSyntax && held.Name.Identifier.ValueText is "Enqueue" or "Dequeue" or "Push" or "Pop" or "Clear"
                    && model.GetTypeInfo(element).Type is ITypeSymbol kept && (IsQueue(kept) || IsStack(kept)))
                    return;
                receiver = element.Expression;
                kind = "key";
                asks = new[] { "ContainsKey", "TryGetValue", "TryAdd", "GetValueOrDefault", "Keys", "Remove" };
                message = $"If the key is missing, `{Short(element)}` returns the default value instead of throwing. Check with `{Short(receiver)}.TryGetValue(key, out var value)`, or use `GetValueOrDefault(key)` if that's intended.";
            }
            else if (at is InvocationExpressionSyntax call && method != null && call.Expression is MemberAccessExpressionSyntax access)
            {
                receiver = access.Expression;
                var owner = method.ContainingType;
                if (IsQueue(owner) && method.Name is "Dequeue" or "Peek" || IsStack(owner) && method.Name is "Pop" or "Peek")
                {
                    bool queue = IsQueue(owner);
                    kind = "empty";
                    asks = new[] { "Count", "TryDequeue", "TryPeek", "TryPop", "Contains" };
                    message = $"`{Short(call)}` returns the default value when the {(queue ? "queue" : "stack")} is empty, instead of throwing. Check `{Short(receiver)}.Count > 0` first, or use `{(queue ? (method.Name == "Peek" ? "TryPeek" : "TryDequeue") : (method.Name == "Peek" ? "TryPeek" : "TryPop"))}(out var item)`.";
                }
                else if (IsCollection(owner, "Dictionary") && method.Name == "Add")
                {
                    kind = "added";
                    asks = new[] { "ContainsKey", "TryGetValue", "Remove", "Clear" };
                    message = $"`{Short(call)}` replaces the value if the key already exists, instead of throwing. Check `ContainsKey(key)` first, or use `TryAdd`.";
                }
                else
                {
                    return;
                }
            }
            else
            {
                return;
            }
            var scope = (SyntaxNode)at.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() ?? at.SyntaxTree.GetRoot();
            if (throwsHinted.Contains((scope, kind)))
                return;
            var collection = model.GetSymbolInfo(receiver is MemberAccessExpressionSyntax field ? field.Name : receiver).Symbol;
            // Asked first: what the method reads of the same collection before this line
            bool asked = collection != null && scope.Under<MemberAccessExpressionSyntax>()
                .Any(read => read.SpanStart < at.SpanStart && asks.Contains(read.Name.Identifier.ValueText) && Names(read.Expression, collection));
            // ...or, for a key, the same map written before (`byLane[0] = best; ... byLane[0]`)
            if (!asked && kind == "key")
                asked = scope.Under<AssignmentExpressionSyntax>().Any(write => write.SpanStart < at.SpanStart && write.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    && Strip(write.Left) is ElementAccessExpressionSyntax written && Names(written.Expression, collection));
            // ...or a loop over its keys or entries around the line
            if (!asked && kind == "key")
                asked = at.Ancestors().OfType<ForEachStatementSyntax>().Any(loop => Names(Strip(loop.Expression) is MemberAccessExpressionSyntax keys && keys.Name.Identifier.ValueText == "Keys" ? keys.Expression : loop.Expression, collection));
            if (asked)
                return;
            throwsHinted.Add((scope, kind));
            Report(at, "PCS0918", message);
        }

        // A foreach over a collection the loop changes: C# stops it with an exception, the simulation goes on.
        void LoopChangeHint(CommonForEachStatementSyntax loop)
        {
            var source = Strip(loop.Expression);
            if (source is MemberAccessExpressionSyntax view && model.GetSymbolInfo(view).Symbol is IPropertySymbol part && IsCollection(part.ContainingType, "Dictionary"))
                source = Strip(view.Expression);
            var type = model.GetTypeInfo(source).Type;
            if (!IsShared(type) || type is IArrayTypeSymbol)
                return;
            var collection = model.GetSymbolInfo(source is MemberAccessExpressionSyntax field ? field.Name : source).Symbol;
            if (collection == null)
                return;
            // (A change of an object or a list the collection holds changes that, and C#'s collection is as it was)
            bool ofElement(SyntaxNode node)
            {
                var parts = (node is AssignmentExpressionSyntax a ? Chain(a.Left).Skip(1) : node is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } ? Chain(on.Expression)
                    : node is PrefixUnaryExpressionSyntax pre ? Chain(pre.Operand).Skip(1) : node is PostfixUnaryExpressionSyntax post ? Chain(post.Operand).Skip(1) : Enumerable.Empty<ExpressionSyntax>()).ToList();
                // (...as is a list in a struct it holds: `bags[key].gems.Add(1)`)
                return parts.Where((part, at) => part is ElementAccessExpressionSyntax && model.GetTypeInfo(part).Type is ITypeSymbol held
                    && (IsDataClass(held) || IsShared(held) || parts.Take(at).Any(inner => IsShared(model.GetTypeInfo(inner).Type)))).Any();
            }
            var change = CollectionChanges(loop.Statement, collection).FirstOrDefault(node => !ofElement(node) && LoopEnds(node, loop) == null); // (`list.Remove(item); break;` ends it)
            if (change == null)
                return;
            var scope = (SyntaxNode)loop.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() ?? loop.SyntaxTree.GetRoot();
            if (!throwsHinted.Add((scope, "changed")))
                return;
            bool list = IsCollection(type, "List") || IsQueue(type) || IsStack(type);
            Report(change, "PCS0918", $"`{Short(change)}` changes `{Short(source)}` while `foreach` is looping over it. Loop over a copy: `foreach (var item in new {CollectionTypeName(type)}({Short(source)}))`.");
        }

        // ThrowsHint as a test that holds: said where a line is written whole
        bool Hinted(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            ThrowsHint(call, method);
            return true;
        }

        static string CollectionTypeName(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);

        // ---- A capacity set ----

        // `list.Capacity = n;`: .NET's memory to plan, which the simulation's collections keep themselves. It says
        // nothing; what it is set to is worked out where that may do something.
        bool IsCapacitySet(ExpressionSyntax e) =>
            e is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression) && a.Left is MemberAccessExpressionSyntax m
            && model.GetSymbolInfo(m).Symbol is IPropertySymbol property && property.Name == "Capacity" && IsShared(property.ContainingType);

        bool CapacitySet(ExpressionStatementSyntax s, int depth)
        {
            if (!IsCapacitySet(s.Expression))
                return false;
            var set = (AssignmentExpressionSyntax)s.Expression;
            // (`Pick().items.Capacity = 10;`: Pick is called)
            var of = ((MemberAccessExpressionSyntax)set.Left).Expression;
            while (Strip(of) is MemberAccessExpressionSyntax member)
                of = member.Expression;
            RoomAsked(of, depth);
            RoomAsked(set.Right, depth);
            return Nothing(KeepsRoom);
        }

        // How much room a collection is asked to have is nothing to the match, but what working it out changes is done
        void RoomAsked(ExpressionSyntax size, int depth)
        {
            if (!Calm(size))
                Line(depth, "_ = " + Expression(size) + ";");
        }
    }
}
