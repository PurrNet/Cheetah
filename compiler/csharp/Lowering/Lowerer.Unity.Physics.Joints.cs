// Unity's OnJointBreak in simulated code, once marked: `[On<Events.JointBroke>] void OnJointBreak(float breakForce)` hears the Box3D
// package's JointBroke, which a joint whose Break Force or Break Torque its step passed sends the object it is on (the
// joint's `b`: the bake joins the object's own body as `b`, its Connected Body or the world as `a`) as it goes, the tick
// it breaks. Unity hands it `currentForce`'s length as the joint broke, even where the torque broke it: the length of
// the event's `force`. The handler is the touch messages' (Unity.Physics.Messages: MessageTrigger, TouchHanded
// and the facts' TouchName come here for it); what is the joint's own is here. Unity never calls a marked one (the
// post-processor renames it), and never sends a simulated object one: its Rigidbody is kinematic and Unity's physics
// isn't stepped for it.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The event a joint message hears, by its name (Identity, MessageEvent). Null for any other: OnJointBreak2D is
        // the 2D physics'
        static string JointEvent(string name) => name == "OnJointBreak" ? "Box3D.JointBroke" : null;

        static bool IsJointMessage(string name) => JointEvent(name) != null;

        // The name the handler reads the event under (Identity.Facts, as TouchName): its form's, `j` (HandlerParameters),
        // so the two are one Purr but for the handler's name. Null for any other method
        static string JointNamed(IMethodSymbol method) =>
            !method.IsStatic && IsIdentity(method.ContainingType) && Has(method, "On") && IsJointMessage(method.Name)
                ? HandlerParameters(JointEvent(method.Name)).Split(' ').Last() : null;

        // What a marked OnJointBreak is handed, as Unity hands it: the force, a float, under any name, or nothing
        static bool IsBreakForce(IParameterSymbol p) => p.Type.SpecialType == SpecialType.System_Single;

        // An unmarked OnJointBreak of an identity (PCS0909): told its form where, marked, it would be said PCS0584 (as
        // Identity.Forms' MarkOrForm), and the mark otherwise
        string JointUnmarked(IMethodSymbol method)
        {
            string name = method.Name;
            var syntax = method.DeclaringSyntaxReferences.Length == 1 ? method.DeclaringSyntaxReferences[0].GetSyntax() as MethodDeclarationSyntax : null;
            string told = syntax != null && JointFormRuns(syntax, method, false)
                ? $"Write it as {JointFormSaid(syntax, method, false)}"
                : MarkIt(name, "On");
            return $"`{name}` never runs here as plain C#, because the simulation moves this object. "
                + told.TrimEnd('.') + $". For effects only, use `[{OnMarkFor(name)}, Local] void {MessageSignature(name)}`.";
        }

        // ---- In the simulation's own form (Identity.Forms) ----

        // A marked OnJointBreak, as Identity.Forms' MessageForm asks of each marked message: said (PCS0584) where its form
        // runs as it does. True for a joint message, said or kept, which the lifecycle's forms then leave
        bool JointForm(MethodDeclarationSyntax method, IMethodSymbol m, string mark)
        {
            if (!IsJointMessage(m.Name))
                return false;
            if (mark == "On" && JointFormRuns(method, m, true))
                Report(method.Identifier, "PCS0584", $"Unity's `{m.Name}` has its own name in the simulation. Write {JointFormSaid(method, m, true)}.");
            return true;
        }

        // The form, as the fix reads it (CodeFixes/FixOffers.cs, FormSaid): `[On<Events.JointBroke>] void OnJointBroke(Events.JointBroke j)`
        string JointFormSaid(MethodDeclarationSyntax method, IMethodSymbol m, bool marked)
        {
            string heard = JointEvent(m.Name);
            var given = m.Parameters.FirstOrDefault(IsBreakForce);
            return "`" + (marked ? "" : $"[{HandlerAttribute(heard)}] ") + string.Concat(method.AttributeLists.Select(l => l + " ")) + $"void {HandlerName(heard)}({HandlerParameters(heard)})`"
                + (given != null && Reads(method, given) ? $", its first line `{JointFirstLine(given.Name)}`" : "");
        }

        // Whether the form runs as the marked message does: as Identity.Forms' FormRunsTheSame asks of a lifecycle
        // message, and of what it is handed, the force alone or nothing (PCS0519 says the rest). A local one keeps
        // Unity's name, as a local touch message does, until its form is settled
        bool JointFormRuns(MethodDeclarationSyntax method, IMethodSymbol m, bool marked)
        {
            var type = m.ContainingType;
            if (m.IsStatic || m.IsVirtual || m.IsOverride || m.IsAbstract || m.MethodKind != MethodKind.Ordinary || !m.ReturnsVoid || !IsIdentity(type) || Has(m, "Local"))
                return false;
            if (BaseIdentity(type) != null || HasSubclasses(type))
                return false;
            if (type.DeclaringSyntaxReferences.Length != 1 || method.FirstAncestorOrSelf<TypeDeclarationSyntax>()?.Modifiers.Any(SyntaxKind.PartialKeyword) != false)
                return false;
            if (method.AttributeLists.SelectMany(l => l.Attributes).Any(a => !(marked && IsMarkAttribute(a, "On") || FormKeeps(a, false) && !IsMarkAttribute(a, "Local"))))
                return false;
            if (m.Parameters.Length > 1 || m.Parameters.Any(p => !IsBreakForce(p)) || NamedInGame(m.Name))
                return false;
            // Objects turned off and on, which Unity's name hears as a lifecycle message's does (Identity.Forms)
            if (switchable || SwitchedRoot(type) != null || HoldsStarts || !marked && GameTurns)
                return false;
            string heard = JointEvent(m.Name);
            if (type.GetMembers(HandlerName(heard)).Any())
                return false;
            // The event's parameter is a name the method has nothing else by
            string named = HandlerParameters(heard).Split(' ').Last();
            return !method.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == named);
        }

        // What a marked OnJointBreak hears, as its trigger is written (Identity.Messages, MessageTrigger): the package's
        // JointBroke, by the name its handler reads it under where it reads the force. Null, said, where it takes what
        // Unity doesn't hand it.
        string JointTrigger(MethodDeclarationSyntax syntax, IMethodSymbol method, IParameterSymbol handled)
        {
            if (handled != null)
            {
                Report(handled.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0519", $"`{method.Name}` can't take `{EventDisplay(handled.Type)}`. Write `[{OnMarkFor(method.Name)}] void {MessageSignature(method.Name)}`, or rename the method to `On{handled.Type.Name}`.");
                return null;
            }
            var taken = method.Parameters.Where(p => !(IsPurr(p.Type, "Entity") || IsPurr(p.Type, "LocalEntity"))).ToList();
            var wrong = taken.FirstOrDefault(p => !IsBreakForce(p)) ?? taken.Skip(1).FirstOrDefault();
            if (wrong != null)
            {
                Report(wrong.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0519", $"`{method.Name}` can't take `{wrong.Type.ToDisplayString()} {wrong.Name}`. Write `[{OnMarkFor(method.Name)}] void {MessageSignature(method.Name)}`.");
                return null;
            }
            var given = taken.FirstOrDefault();
            return JointEvent(method.Name) + (given != null && Reads(syntax, given) ? " " + code.TouchName : "");
        }

        // The lines a marked OnJointBreak's handler starts with (Unity.Physics.Messages, TouchHanded): the force it is
        // handed is no parameter of the handler but a local the handler makes first, of the event's
        List<string> JointHanded(MethodDeclarationSyntax syntax, IMethodSymbol method, List<IParameterSymbol> parameters)
        {
            var lines = new List<string>();
            var given = method.Parameters.FirstOrDefault(IsBreakForce);
            if (given == null)
                return lines;
            parameters.Remove(given);
            if (Reads(syntax, given))
            {
                string kept = Writes(syntax).Any(w => Same(model.GetSymbolInfo(Root(w)).Symbol, given)) ? "mut " : "";
                lines.Add(kept + "float " + given.Name + " = Math.Length(" + code.TouchName + ".force);");
            }
            return lines;
        }
    }
}
