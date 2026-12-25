// After shared.mjs, replay Probe.cs's edit in memory. The stopwatch starts when Roslyn
// receives a generated document, excluding generation, file watching and editor UI.
using System.Diagnostics;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Completion;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Host.Mef;
using Microsoft.CodeAnalysis.Text;

if (args.Length != 2)
    throw new ArgumentException("Expected the Unity project directory and the renamed PurrGameData.cs snapshot.");

var root = Path.GetFullPath(args[0]);
var renamed = SourceText.From(File.ReadAllText(args[1]));
var response = Directory.EnumerateFiles(Path.Combine(root, "Library/Bee/artifacts"),
    "PurrNet.Cheetah.Game.rsp", SearchOption.AllDirectories).MaxBy(File.GetLastWriteTimeUtc)
    ?? throw new FileNotFoundException("Run unity/tests/shared.mjs first to create Unity's compiler response file.");
var lines = File.ReadAllLines(response);
var references = lines.Where(s => s.StartsWith("-r:"))
    .Select(s => MetadataReference.CreateFromFile(Path.GetFullPath(s[3..].Trim('"'), root))).ToArray();
var parse = new CSharpParseOptions(preprocessorSymbols: lines.Where(s => s.StartsWith("-define:")).Select(s => s[8..]));
var options = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, allowUnsafe: true);
var assemblies = MefHostServices.DefaultAssemblies.Append(Assembly.Load("Microsoft.CodeAnalysis.CSharp.Features"))
    .Append(Assembly.Load("Microsoft.CodeAnalysis.CSharp.Workspaces")).Distinct();
using var workspace = new AdhocWorkspace(MefHostServices.Create(assemblies));

// Preserve Unity's assembly boundary. A single-project test misses cross-project caching.
var game = AddProject("PurrNet.Cheetah.Game");
foreach (string line in lines.Where(s => s.StartsWith("\"Packages/") && s.EndsWith(".cs\"")))
{
    string file = Path.Combine(root, line.Trim('"'));
    game = game.AddDocument(Path.GetFileName(file), File.ReadAllText(file), filePath: file).Project;
}
var data = game.Documents.Single(d => d.Name == "PurrGameData.cs");
var original = await data.GetTextAsync();
Apply(game.Solution);
string source = File.ReadAllText(Path.Combine(root, "Assets/Rules.cs"));
int position = source.IndexOf("CalculateDamage(", StringComparison.Ordinal);
if (position < 0) throw new InvalidDataException("Expected the original Combat.CalculateDamage call in Rules.cs.");
var caller = AddProject("Assembly-CSharp").AddProjectReference(new ProjectReference(game.Id)).AddDocument("Rules.cs", source);
Apply(caller.Project.Solution);
workspace.OpenDocument(caller.Id);
var version = await workspace.CurrentSolution.GetDocument(caller.Id)!.GetTextVersionAsync();

Console.WriteLine($"Roslyn {typeof(CompletionService).Assembly.GetName().Version}");
await Check("warmup", original, false);
await Check("rename", renamed, true);
await Check("repair", original, false);

Project AddProject(string name) => workspace.AddProject(name, LanguageNames.CSharp)
    .WithCompilationOptions(options).WithParseOptions(parse).AddMetadataReferences(references);

void Apply(Solution solution)
{
    if (!workspace.TryApplyChanges(solution)) throw new InvalidOperationException("Roslyn rejected the project update.");
}

async Task Check(string phase, SourceText generated, bool changed)
{
    var timer = Stopwatch.StartNew();
    Apply(workspace.CurrentSolution.WithDocumentText(data.Id, generated));
    var current = workspace.CurrentSolution.GetDocument(caller.Id)!;
    if (await current.GetTextVersionAsync() != version) throw new Exception("Rules.cs changed during the API update.");
    var model = await current.GetSemanticModelAsync();
    var errors = model!.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToArray();
    long diagnostics = timer.ElapsedMilliseconds;
    if (changed ? errors.Length != 1 || errors[0].Id != "CS0117" || errors[0].Location.SourceSpan.Start != position
                : errors.Length != 0)
        throw new Exception($"{phase} expected {(changed ? "CS0117 at CalculateDamage" : "no errors")}, got {string.Join(", ", errors.AsEnumerable())}");

    bool Expected(HashSet<string> names) => names.Contains("CreateStats") && names.Contains("CalculateDamage") != changed
        && names.Contains("Damage9") == changed && names.Contains("NewFunc") == changed;

    var fixedNames = await Complete(current, position);
    bool stale = !Expected(fixedNames);
    if (phase == "warmup" && stale) throw new Exception($"Missing initial completions. Got {string.Join(", ", fixedNames)}");

    // A speculative keystroke starts a fresh request without changing the open caller.
    var text = (await current.GetTextAsync()).WithChanges(new TextChange(new TextSpan(position, 0), changed ? "D" : "C"));
    var typedNames = await Complete(current.WithText(text), position + 1);
    if (!Expected(typedNames)) throw new Exception($"{phase} wrong completions after typing. Got {string.Join(", ", typedNames)}");
    Console.WriteLine($"{phase} {(changed ? "CS0117" : "clean")} at {diagnostics} ms, fixed cursor {(stale ? "stale" : "current")}, " +
        $"completions after typing at {timer.ElapsedMilliseconds} ms");

    var compilation = await workspace.CurrentSolution.GetProject(game.Id)!.GetCompilationAsync();
    foreach (var error in compilation!.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error))
        throw new Exception($"{phase} generated API failed to compile. {error}");
}

static async Task<HashSet<string>> Complete(Document document, int position)
{
    var service = CompletionService.GetService(document) ?? throw new Exception("C# completion service unavailable.");
    var list = await service.GetCompletionsAsync(document, position);
    return list.ItemsList.Select(item => item.DisplayText).ToHashSet();
}
