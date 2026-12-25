// One call, one command: where plain C#'s call of a method of a simulated class (a click's `EndPlayerTurn()`, a
// button's) reaches more than one method that changes the match, the method it calls is made the command, and the
// methods under it stay as they are, the simulation's code once it is one. Made commands one by one, each would be asked
// apart and run at the end of a tick, after the code that asked it, and a coroutine under the call would be a match's
// task that asks a command, which purrc refuses ("a task runs in one world"): the call's method made one runs the whole
// of it at one tick, in its order. A method under it that plain C# calls from elsewhere too stays as written as well:
// the call there is asked of the server as plain C#'s other calls of the simulation's methods are, in a later round,
// once the command is made.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        sealed partial class Pass
        {
            // The method plain C# calls, made the command in place of those under it
            sealed class Top
            {
                public string Key;
                public MethodDeclarationSyntax Method;
                public PortText File;
                public IMethodSymbol Symbol;
                public List<string> Changes = new List<string>();   // Each method of it and under it that changes the match
                public List<string> Elsewhere = new List<string>(); // Those plain C# calls from elsewhere too, with where
            }

            // A method of a class the port makes simulated, by key, as the lowering's words name it, that the lowering says
            // changes the match from plain C# -> the method plain C# calls that is made the command in its place
            Dictionary<string, Top> Above()
            {
                var above = new Dictionary<string, Top>(StringComparer.Ordinal);
                var changes = new HashSet<string>(last.Where(d => d.Id == "PCS0506" || d.Id == "PCS0532").Select(d => MethodAt(d.Location, out _)).Where(k => k != null), StringComparer.Ordinal);
                if (changes.Count < 2)
                    return above;
                // The methods of the classes made simulated, and where each is named: by a call or handed on, in a method
                // of the scripts (its key) or outside one ("")
                var methods = new SortedDictionary<string, (MethodDeclarationSyntax Method, PortText File, IMethodSymbol Symbol)>(StringComparer.Ordinal);
                var names = new Dictionary<string, HashSet<string>>(StringComparer.Ordinal);       // A method -> those its code names
                var namedIn = new Dictionary<string, List<(string Key, PortText File)>>(StringComparer.Ordinal);
                foreach (var tree in lastCompilation.SyntaxTrees)
                {
                    var file = FileOf(tree);
                    if (file == null)
                        continue;
                    var model = lastCompilation.GetSemanticModel(tree);
                    foreach (var declared in tree.GetRoot().DescendantNodes().OfType<MethodDeclarationSyntax>())
                        if (model.GetDeclaredSymbol(declared) is IMethodSymbol symbol && OfSimulated(symbol) is string key)
                            methods[key] = (declared, file, symbol);
                    foreach (var name in tree.GetRoot().DescendantNodes().OfType<SimpleNameSyntax>())
                    {
                        var info = model.GetSymbolInfo(name);
                        if (!((info.Symbol ?? info.CandidateSymbols.FirstOrDefault()) is IMethodSymbol target) || !(OfSimulated(target) is string key))
                            continue;
                        var caller = name.FirstAncestorOrSelf<MemberDeclarationSyntax>(m => m is MethodDeclarationSyntax || m is PropertyDeclarationSyntax || m is FieldDeclarationSyntax || m is ConstructorDeclarationSyntax);
                        string from = caller is MethodDeclarationSyntax m && m.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax type ? MethodKey(file, type, m) : "";
                        if (!namedIn.TryGetValue(key, out var list))
                            namedIn[key] = list = new List<(string, PortText)>();
                        list.Add((from, file));
                        if (from.Length > 0)
                        {
                            if (!names.TryGetValue(from, out var named))
                                names[from] = named = new HashSet<string>(StringComparer.Ordinal);
                            named.Add(key);
                        }
                    }
                }
                foreach (var pair in methods)
                {
                    var (method, file, symbol) = pair.Value;
                    if (!PlainCalls(pair.Key, method, symbol, namedIn))
                        continue;
                    // What its code runs of the simulated classes' methods, to the end
                    var group = new SortedSet<string>(StringComparer.Ordinal) { pair.Key };
                    var next = new Queue<string>(new[] { pair.Key });
                    while (next.Count > 0)
                        foreach (var key in names.TryGetValue(next.Dequeue(), out var named) ? named : Enumerable.Empty<string>())
                            if (methods.TryGetValue(key, out var under) && Unmarked(under.Method) && group.Add(key))
                                next.Enqueue(key);
                    var top = new Top { Key = pair.Key, Method = method, File = file, Symbol = symbol };
                    var left = group.Where(changes.Contains).ToList();
                    if (left.Count < 2)
                        continue;
                    foreach (var key in left)
                    {
                        top.Changes.Add(methods[key].Symbol.Name);
                        var from = namedIn.TryGetValue(key, out var where) ? where.Select(n => n.Key).Where(k => !group.Contains(k)).Distinct().ToList() : new List<string>();
                        if (key != pair.Key && from.Count > 0)
                            top.Elsewhere.Add($"`{methods[key].Symbol.Name}` ({string.Join(", ", from.Select(k => k.Length == 0 ? "outside a method" : $"`{k.Substring(k.LastIndexOf('|') + 1)}`"))})");
                    }
                    foreach (var key in left.Where(k => !above.ContainsKey(k)))
                        above[key] = top;
                }
                return above;
            }

            // Why the method plain C# calls is made the command, said
            static string OneCommand(Top top, string callers)
            {
                static string Names(IEnumerable<string> names) => string.Join(", ", names.Select(n => $"`{n}`"));
                var under = top.Changes.Where(c => c != top.Symbol.Name).ToList();
                return $"it changes simulation state in several methods ({Names(top.Changes)}) from plain C# ({callers}). Calling it now asks the server once, and all of it runs on every machine."
                    + (under.Count > 0 ? $" {Names(under)} {(under.Count == 1 ? "stays" : "stay")} as written." : "")
                    + (top.Elsewhere.Count > 0 ? $" Plain C# also calls {string.Join(" and ", top.Elsewhere)}, which asks the server too." : "");
            }

            // A method's key where it is of a class the port makes simulated, or that is so already
            string OfSimulated(IMethodSymbol method)
            {
                foreach (var reference in method.OriginalDefinition.DeclaringSyntaxReferences)
                {
                    if (reference.GetSyntax() is MethodDeclarationSyntax declared && declared.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax type
                        && FileOf(declared.SyntaxTree) is PortText file && plan.Ported.Contains(file))
                    {
                        string owner = PortPlan.Key(file, type.Identifier.ValueText);
                        if (plan.Converted.Contains(owner) || plan.Identities.Contains(owner))
                            return MethodKey(file, type, declared);
                    }
                }
                return null;
            }

            // A method of the scripts' own that is neither one of Unity's messages nor marked: what the simulation runs
            // when the code it is under runs
            static bool Unmarked(MethodDeclarationSyntax method) =>
                Lowerer.MarkFor(method.Identifier.ValueText) == null && !method.AttributeLists.SelectMany(l => l.Attributes).Any()
                && (method.Body != null || method.ExpressionBody != null);

            // Whether only plain C# calls the method, and a command can be made of it as it is: each call in a message the
            // port keeps plain that asks it on a click, or in a script it leaves alone; or none, a button's or a
            // UnityEvent's. A command is an ordinary method of an object, which returns nothing a script reads
            bool PlainCalls(string key, MethodDeclarationSyntax method, IMethodSymbol symbol, Dictionary<string, List<(string Key, PortText File)>> namedIn)
            {
                if (!Unmarked(method) || symbol.IsStatic || symbol.IsGenericMethod || symbol.MethodKind != MethodKind.Ordinary || symbol.IsAbstract || symbol.IsOverride || symbol.IsVirtual
                    || symbol.Parameters.Any(p => p.RefKind != RefKind.None || p.IsParams) || commands.ContainsKey(key) || refusedCommands.ContainsKey(key) || SubscribedToSimulated(symbol))
                    return false;
                string returns = method.ReturnType.ToString();
                if (returns != "void" && (returns.EndsWith("IEnumerator", StringComparison.Ordinal) || ReadsValue(symbol, returns) != null || Voided(method) == null))
                    return false;
                if (!namedIn.TryGetValue(key, out var named))
                    return true;
                return named.All(n => !plan.Ported.Contains(n.File)
                    || plan.PlainMessages.TryGetValue(n.Key, out var plain) && plain.Calls.Contains(symbol.Name));
            }
        }
    }
}
