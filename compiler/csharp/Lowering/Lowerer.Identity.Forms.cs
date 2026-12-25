// A marked Unity message the simulation's own form says: `[On<Events.Spawned>] void Start()` is
// `[On<Events.Spawned>] void OnSpawned()`, and `[Simulate] void Update()` is `[Simulate] void OnTick()`. Unity's names
// are its own object's, never the simulation's: a marked one is an error (PCS0584) where its form runs as it does,
// which the fix writes (CodeFixes/FixOffers.cs) and the porter with it (compiler/csharp/Porter).

using System;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A marked message of an identity's, kept under Unity's name (MessageKept): said where its form runs the same
        void MessageForm(MethodDeclarationSyntax method, IMethodSymbol m, string mark)
        {
            if (JointForm(method, m, mark)) // OnJointBreak's (Unity.Physics.Joints)
                return;
            // An [On<...>, Local] message is this machine's code, which Unity's own message is already: said in every class,
            // a part of one too, with the mark to take off (the fix does), never a form, as an instance [On<...>, Local] of a
            // moment under a name of its own is refused for the same (Identity.Views, PCS0553)
            if (mark == "On" && Has(m, "Local") && m.Name is "Awake" or "Start" or "OnEnable" or "OnDisable" or "OnDestroy")
            {
                Report(method.Identifier, "PCS0584", $"Unity already calls `{m.Name}` on this machine. Remove the attributes: `void {m.Name}()`.");
                return;
            }
            if (MessageMark(m.Name) != mark || !FormRunsTheSame(method, m, true))
                return;
            if (mark == "Simulate")
            {
                string form = TickForm(method, true);
                Report(method.Identifier, "PCS0584", $"Unity calls `{m.Name}` itself. For the simulation's tick, write `{form}`.");
            }
            else
            {
                string heard = FormEvent(m.Name);
                string form = HandlerForm(method, m, true);
                Report(method.Identifier, "PCS0584", $"Unity calls `{m.Name}` itself. For the simulation's event, write `{form}`.");
            }
        }

        // What an unmarked message that changes simulation state is told to do: be written in its form, where marked it
        // would be said PCS0584, and otherwise marked (MarkIt). The fix reads either (CodeFixes/FixOffers.cs, MarkMessage)
        string MarkOrForm(string message, string mark, IMethodSymbol method)
        {
            if (method == null || method.Name != message || MessageMark(message) != mark
                || method.DeclaringSyntaxReferences.Length != 1 || !(method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax syntax)
                || !FormRunsTheSame(syntax, method, false))
                return MarkIt(message, mark, method);
            if (mark == "Simulate")
                return $"Write it as `{TickForm(syntax, false)}`";
            return $"Write it as `{HandlerForm(syntax, method, false)}`";
        }

        // A lifecycle message's form: `[On<Events.Spawned>] void OnSpawned()`, a coroutine's IEnumerator. Its own
        // extra parameters (like `ref Stamps stamps`) are kept; `[On<Events.Spawned>]` is added where it has no mark yet.
        string HandlerForm(MethodDeclarationSyntax method, IMethodSymbol m, bool marked) =>
            (marked ? "" : $"[{HandlerAttribute(FormEvent(m.Name))}] ") + string.Concat(method.AttributeLists.Select(l => l + " "))
            + $"{(IsEnumerator(m.ReturnType) ? "IEnumerator" : "void")} {HandlerName(FormEvent(m.Name))}({FormParameters(method, m)})";

        // A tick's form: `[Simulate] void OnTick()`, keeping any attributes beside `[Simulate]` and any parameters.
        string TickForm(MethodDeclarationSyntax method, bool marked) =>
            (marked ? "" : "[Simulate] ") + string.Concat(method.AttributeLists.Select(l => l + " "))
            + $"void {TickName}({method.ParameterList.Parameters})";

        // The class of an attribute as written: `[With(typeof(Owner))]`'s WithAttribute, `[With<Owner>]`'s too
        INamedTypeSymbol AttributeClass(AttributeSyntax a) => (ModelOf(a).GetSymbolInfo(a).Symbol as IMethodSymbol)?.ContainingType;

        bool IsMarkAttribute(AttributeSyntax a, string mark) => AttributeClass(a) is INamedTypeSymbol c && c.Name == mark + "Attribute" && IsPurrApi(c);

        // The attributes a form takes beside its mark as they are, which Purr's declaration is given alike under either
        // name: a filter (`With`, `Without`) and an order (`Before`, `After`, `Stage`), and a handler's `Local`. Another
        // one's meaning beside a new name isn't known, and the message keeps Unity's
        bool FormKeeps(AttributeSyntax a, bool tick) =>
            AttributeClass(a) is INamedTypeSymbol c && IsPurrApi(c)
            && (c.Name is "WithAttribute" or "WithoutAttribute" or "BeforeAttribute" or "AfterAttribute" or "StageAttribute" || !tick && c.Name == "LocalAttribute");

        string FormParameters(MethodDeclarationSyntax method, IMethodSymbol m)
        {
            string heard = FormEvent(m.Name);
            string own = method.ParameterList.Parameters.ToString();
            string formParams = HandlerParameters(heard);
            if (formParams.Length == 0 || TakesEvent(m))
                return own;
            return own.Length == 0 ? formParams : formParams + ", " + own;
        }

        // Whether a marked message takes its form's event already
        bool TakesEvent(IMethodSymbol m) => m.Parameters.Any(p => p.Type is INamedTypeSymbol t && t.Name == FormEvent(m.Name) && IsPurrApi(t));

        // Whether the message's form runs as it does: what makes Unity's name mean more is in none of it.
        bool FormRunsTheSame(MethodDeclarationSyntax method, IMethodSymbol m, bool marked)
        {
            var type = m.ContainingType;
            if (m.IsStatic || m.IsVirtual || m.IsOverride || m.IsAbstract || m.MethodKind != MethodKind.Ordinary || !IsIdentity(type))
                return false;
            // A class above or under another: its messages are written for each class region (Identity.Inherit)
            if (BaseIdentity(type) != null || HasSubclasses(type))
                return false;
            // A part of the class elsewhere: the fix writes one method's head
            if (type.DeclaringSyntaxReferences.Length != 1 || method.FirstAncestorOrSelf<TypeDeclarationSyntax>()?.Modifiers.Any(SyntaxKind.PartialKeyword) != false)
                return false;
            // Beside the mark, only what the form takes as it is (FormKeeps)
            string mark = MessageMark(m.Name);
            if (method.AttributeLists.SelectMany(l => l.Attributes).Any(a => !(marked && IsMarkAttribute(a, mark) || FormKeeps(a, mark == "Simulate"))))
                return false;
            // The message named somewhere, which a new name would leave behind: a call, `nameof(Start)`,
            // `StopCoroutine("Start")`, `Invoke("Awake", 1)`
            if (NamedInGame(m.Name))
                return false;
            // The class's messages under Unity's names, marked or not
            var messages = type.GetMembers().OfType<IMethodSymbol>().Where(x => !x.IsStatic && MessageMark(x.Name) != null).ToList();
            if (m.Name == "Update")
            {
                if (!m.ReturnsVoid || m.IsAsync)
                    return false;
                // `FixedUpdate` follows the physics step, and `LateUpdate` runs after every `Update` by its name
                if (messages.Any(x => x.Name == "FixedUpdate" || x.Name == "LateUpdate"))
                    return false;
                if (IdentityTypes().Any(t => t.GetMembers("LateUpdate").OfType<IMethodSymbol>().Any(x => !x.IsStatic)))
                    return false;
                return !type.GetMembers(TickName).Any();
            }
            if (!(m.Name is "Awake" or "Start" or "OnEnable" or "OnDisable" or "OnDestroy"))
                return false;
            // The form is written as the message whose moment its event is (MessageOf), turned objects and all
            string heard = FormEvent(m.Name);
            if (marked && OnEventType(m) is INamedTypeSymbol on && !(on.Name == heard && IsPurrApi(on)))
                return false;
            if (m.Parameters.Any(p => IsEvent(p.Type) && !(p.Type.Name == heard && IsPurrApi(p.Type))))
                return false;
            return !type.GetMembers(HandlerName(heard)).Any();
        }

        // Whether the game's code names `name` other than as a declaration's: an identifier (a call, `nameof`), or a
        // string that is the name (what Unity's StartCoroutine, StopCoroutine, Invoke and SendMessage take)
        readonly System.Collections.Generic.Dictionary<string, bool> namedInGame = new System.Collections.Generic.Dictionary<string, bool>(StringComparer.Ordinal);
        bool NamedInGame(string name)
        {
            if (namedInGame.TryGetValue(name, out bool named))
                return named;
            named = GameTrees(name).Any(tree => tree.GetRoot().DescendantTokens().Any(t =>
                t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == name && t.Parent is IdentifierNameSyntax
                || t.IsKind(SyntaxKind.StringLiteralToken) && t.ValueText == name));
            namedInGame[name] = named;
            return named;
        }

        // Whether the game's text turns an object off or a script on anywhere, reached by the simulation or not (the
        // words Actives looks for first)
        bool? gameTurns;
        bool GameTurns => gameTurns ?? (gameTurns = GameTrees().Any(tree =>
        {
            var text = tree.GetText().ToString();
            return text.IndexOf("SetActive", StringComparison.Ordinal) >= 0 || text.IndexOf("activeSelf", StringComparison.Ordinal) >= 0
                || text.IndexOf("activeInHierarchy", StringComparison.Ordinal) >= 0 || text.IndexOf("enabled", StringComparison.Ordinal) >= 0
                || text.IndexOf("isActiveAndEnabled", StringComparison.Ordinal) >= 0;
        })).Value;
    }
}
