// reference <unity|godot> <folder of C#>: the public types of the sources in a folder, with what their doc comments say, as
// JSON for tools/reference.mjs. The sources are read by the C# compiler but not built, so what only compiles in the
// engine's editor is read too. A type with no summary is plumbing: `unsaid`, which no page shows, and by which a type
// that's given one isn't taken for a new one.

using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Xml.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

bool godot = args[0] == "godot";
string root = Path.GetFullPath(args[1]);
// As the engine compiles it in a project that has every optional package, and in a built game, not the editor
string[] defines = godot ? ["GODOT"] : ["UNITY_2022_3_OR_NEWER", "UNITY_6000_0_OR_NEWER", "PURR_UNITY_PHYSICS", "PURR_UNITY_PHYSICS2D", "PURR_UNITY_ANIMATION",
    "PURR_UNITY_VEHICLES", "PURR_UNITY_AI", "PURR_AI_NAVIGATION", "PURR_AI_NAVIGATION_2", "PURR_INPUT_ACTIONS", "PURR_INPUT_SYSTEM", "PURR_UNITY_TILEMAP"];
string[] stubs = godot ? ["GodotSharp"] : ["UnityEngine.CoreModule", "Unity.Mathematics", "PurrNet.Runtime"];

var options = new CSharpParseOptions(LanguageVersion.Preview, DocumentationMode.Parse, preprocessorSymbols: defines);
var trees = Directory.EnumerateFiles(root, "*.cs", SearchOption.AllDirectories).Where(f => !Path.GetRelativePath(root, f).Contains('~'))
    .OrderBy(f => f, StringComparer.Ordinal).Select(f => CSharpSyntaxTree.ParseText(File.ReadAllText(f), options, f)).ToList();
var references = ((string)AppContext.GetData("TRUSTED_PLATFORM_ASSEMBLIES")).Split(Path.PathSeparator)
    .Where(f => !f.StartsWith(AppContext.BaseDirectory, StringComparison.OrdinalIgnoreCase))
    .Concat(stubs.Select(s => Path.Combine(AppContext.BaseDirectory, s + ".dll"))).Select(f => MetadataReference.CreateFromFile(f));
var compilation = CSharpCompilation.Create("api", trees, references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, allowUnsafe: true));

var shown = new SymbolDisplayFormat(
    typeQualificationStyle: SymbolDisplayTypeQualificationStyle.NameAndContainingTypes,
    genericsOptions: SymbolDisplayGenericsOptions.IncludeTypeParameters,
    memberOptions: SymbolDisplayMemberOptions.IncludeParameters | SymbolDisplayMemberOptions.IncludeType | SymbolDisplayMemberOptions.IncludeRef | SymbolDisplayMemberOptions.IncludeConstantValue,
    parameterOptions: SymbolDisplayParameterOptions.IncludeType | SymbolDisplayParameterOptions.IncludeName | SymbolDisplayParameterOptions.IncludeDefaultValue | SymbolDisplayParameterOptions.IncludeParamsRefOut | SymbolDisplayParameterOptions.IncludeExtensionThis,
    miscellaneousOptions: SymbolDisplayMiscellaneousOptions.UseSpecialTypes | SymbolDisplayMiscellaneousOptions.IncludeNullableReferenceTypeModifier);
var named = shown.WithMemberOptions(SymbolDisplayMemberOptions.None).WithParameterOptions(SymbolDisplayParameterOptions.None);

var types = new List<object>();
var left = new List<string>();
void Space(INamespaceSymbol space)
{
    foreach (var type in space.GetTypeMembers().OrderBy(t => t.Name, StringComparer.Ordinal).ThenBy(t => t.Arity))
        Type(type);
    foreach (var inner in space.GetNamespaceMembers().OrderBy(n => n.Name, StringComparer.Ordinal))
        Space(inner);
}
void Type(INamedTypeSymbol type)
{
    if (!Public(type) || Hidden(type))
        return;
    string summary = Said(type);
    if (summary == "")
        left.Add(type.ToDisplayString(named));
    bool attribute = Bases(type).Any(b => b.Name == "Attribute");
    types.Add(new
    {
        name = attribute ? Regex.Replace(type.ToDisplayString(named), "Attribute(?=<|$)", "") : type.ToDisplayString(named),
        kind = attribute ? "attribute" : type.TypeKind switch { TypeKind.Struct => "struct", TypeKind.Interface => "interface", TypeKind.Enum => "enum", TypeKind.Delegate => "delegate", _ => type.IsStatic ? "static class" : "class" },
        @base = type.TypeKind == TypeKind.Class && type.BaseType is { SpecialType: not SpecialType.System_Object } up && !attribute ? up.ToDisplayString(named) : null,
        signature = type.TypeKind == TypeKind.Delegate ? type.DelegateInvokeMethod.ToDisplayString(shown).Replace("Invoke(", type.ToDisplayString(named) + "(") : null,
        @namespace = type.ContainingNamespace.IsGlobalNamespace ? "" : type.ContainingNamespace.ToDisplayString(),
        file = At(type),
        summary,
        unsaid = summary == "",
        members = type.TypeKind == TypeKind.Delegate ? [] : type.GetMembers().Where(m => Public(m) && !Hidden(m)).Select(m => Member(type, m)).Where(m => m != null).ToList(),
    });
    foreach (var inner in type.GetTypeMembers())
        Type(inner);
}
object Member(INamedTypeSymbol of, ISymbol member)
{
    if (member.IsImplicitlyDeclared || member.IsOverride || member is INamedTypeSymbol)
        return null;
    string kind = member switch
    {
        IFieldSymbol { ContainingType.TypeKind: TypeKind.Enum } => "value",
        IFieldSymbol { IsConst: true } => "constant",
        IFieldSymbol or IPropertySymbol => "property",
        IEventSymbol => "event",
        IMethodSymbol { MethodKind: MethodKind.Constructor } => "constructor",
        IMethodSymbol { MethodKind: MethodKind.Ordinary } => "method",
        _ => null,                      // Operators, conversions and what has a property's or an event's own row
    };
    string summary = Said(member);
    if (kind == null || Implements(member) is { } said && summary == "" && Hidden(said))
        return null;
    string signature = kind == "value" ? member.Name : member.ToDisplayString(shown);
    if (kind == "constructor")
        signature = Regex.Replace(signature, "Attribute(?=[<(])", "");
    return new { name = member is IPropertySymbol { IsIndexer: true } ? "this[]" : member.Name, kind, @static = member.IsStatic && kind is "property" or "method" or "event", signature, summary, file = At(member) };
}

// Declared public or protected all the way up
bool Public(ISymbol symbol) => symbol.DeclaredAccessibility is Accessibility.Public or Accessibility.Protected or Accessibility.ProtectedOrInternal;
bool Hidden(ISymbol symbol) => symbol.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute")
    || symbol.GetAttributes().Any(a => a.AttributeClass?.Name is "EditorBrowsableAttribute" && a.ConstructorArguments.FirstOrDefault().Value is 1);
IEnumerable<INamedTypeSymbol> Bases(INamedTypeSymbol type)
{
    for (var up = type.BaseType; up != null; up = up.BaseType)
        yield return up;
}
ISymbol Implements(ISymbol member) => member.ContainingType.AllInterfaces.SelectMany(i => i.GetMembers(member.Name))
    .FirstOrDefault(m => SymbolEqualityComparer.Default.Equals(member.ContainingType.FindImplementationForInterfaceMember(m), member));
string At(ISymbol symbol)
{
    // Of a class in several files, the one with its summary
    var node = symbol.DeclaringSyntaxReferences.OrderByDescending(r => Comment(r.GetSyntax()) != null).First();
    return Path.GetRelativePath(root, node.SyntaxTree.FilePath).Replace('\\', '/');
}

DocumentationCommentTriviaSyntax Comment(SyntaxNode node)
{
    if (node is VariableDeclaratorSyntax)
        node = node.Parent.Parent;
    return node.GetLeadingTrivia().Select(t => t.GetStructure()).OfType<DocumentationCommentTriviaSyntax>().LastOrDefault();
}

// The summary as Markdown, "" for none; of `inheritdoc`, or of a member with none, what it names or else the interface's
string Said(ISymbol symbol)
{
    string xml = symbol.GetDocumentationCommentXml() ?? "";
    if (xml.Contains("<inheritdoc") && symbol.DeclaringSyntaxReferences.Select(r => Comment(r.GetSyntax())).FirstOrDefault(c => c != null) is { } written
        && written.DescendantNodes().OfType<XmlCrefAttributeSyntax>().FirstOrDefault() is { } named)
    {
        var found = compilation.GetSemanticModel(named.SyntaxTree).GetSymbolInfo(named.Cref);
        return Said(found.Symbol ?? found.CandidateSymbols.FirstOrDefault() ?? throw new Exception($"{At(symbol)}: {symbol.ToDisplayString()} takes the comment of {named.Cref}, which isn't there"));
    }
    if (xml == "" || xml.Contains("<inheritdoc"))
        return symbol is not INamedTypeSymbol && Implements(symbol) is { } from ? Said(from) : "";
    XElement comment;
    try { comment = XElement.Parse(xml, LoadOptions.PreserveWhitespace); }
    catch (System.Xml.XmlException e) { throw new Exception($"{At(symbol)}: the comment of {symbol.ToDisplayString()} isn't XML: {e.Message}"); }
    var parts = comment.Elements().Where(e => e.Name.LocalName is "summary" or "remarks" or "example").Select(Words).ToList();
    return string.Join("\n\n", parts.Where(p => p != "").Distinct()); // (a partial type may say it in each of its files)
}
string Words(XElement element) => Regex.Replace(Regex.Replace(string.Concat(element.Nodes().Select(Word)), @"[ \t]*\n[ \t]*(?!\n)", m => "\n"), "\n{3,}", "\n\n").Trim();
string Word(XNode node)
{
    if (node is XText text)
        return Regex.Replace(text.Value, @"\s+", " ");
    if (node is not XElement e)
        return "";
    switch (e.Name.LocalName)
    {
        case "c": return "`" + Regex.Replace(e.Value, @"\s+", " ").Trim() + "`";
        case "code":
            var lines = e.Value.Trim('\n', '\r').Split('\n').Select(l => l.TrimEnd()).ToList();
            int indent = lines.Where(l => l.Trim() != "").Select(l => l.Length - l.TrimStart().Length).DefaultIfEmpty(0).Min();
            return "\n\n```csharp\n" + string.Join("\n", lines.Select(l => l.Length >= indent ? l[indent..] : l)).Trim('\n') + "\n```\n\n";
        case "see" or "seealso":
            string to = (string)e.Attribute("cref") ?? (string)e.Attribute("langword") ?? "";
            return "`" + Regex.Replace(Regex.Replace(to, @"^[A-Z!]:|\(.*$|`+\d+", ""), @"^.*?([^.]+(?:\.[^.]+)?)$", m => to.StartsWith("T:") ? m.Value.Split('.')[^1] : m.Groups[1].Value) + "`";
        case "paramref" or "typeparamref": return "`" + (string)e.Attribute("name") + "`";
        case "para": return "\n\n" + Words(e) + "\n\n";
        case "br": return " ";
        case "list": return "\n\n" + string.Join("\n", e.Elements().Select(i => "* " + Words(i).Replace("\n", " "))) + "\n\n";
        case "item" or "term" or "description" or "b" or "i": return Words(e);
        default: throw new Exception($"<{e.Name.LocalName}> in a doc comment isn't one tools/reference/csharp reads: {e}");
    }
}

Space(compilation.Assembly.GlobalNamespace);
Console.OutputEncoding = new System.Text.UTF8Encoding(false);
Console.Write(JsonSerializer.Serialize(new { types, left }, new JsonSerializerOptions { WriteIndented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping }));
