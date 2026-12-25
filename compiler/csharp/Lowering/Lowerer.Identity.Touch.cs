// A finger on the screen, as a Unity script reads it.
//
// `Input.touchCount`, `Input.GetTouch(i)`, `Input.touches` and a touch's `phase`, `fingerId` and `deltaPosition` are a
// read of the simulation's touch screen (`devices.touchscreen`), the owner's like a key: each finger's press, its id
// and what it moved are sent where the code reads them. Unity numbers the fingers on the screen from 0, in no slot;
// the simulation keeps a finger in its slot while it touches. So `GetTouch(n)` is the nth finger on the screen this
// tick, the first to touch first (by the devices' touch ids, which grow), and its `fingerId` is its slot: a small
// number that stays while the finger touches and is given again, as Unity's is. A finger's place on the screen is
// this machine's: read through `Camera.main` it is the player's input (Identity.Screen), and a [View] method reads it
// as it is.
//
// The Input System's `Touchscreen.current`, its `primaryTouch` and `touches[i]` are the devices' own by the same names
// (Identity.Input, `ControlOf`).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsUnityTouch(ITypeSymbol type) => type is INamedTypeSymbol t && t.Name == "Touch" && t.TypeKind == TypeKind.Struct && IsUnity(t);

        // UnityEngine.TouchPhase and the Input System's, each a number in the simulation, as Unity numbers them
        static bool IsTouchPhase(ITypeSymbol type) =>
            type is INamedTypeSymbol t && t.Name == "TouchPhase" && t.TypeKind == TypeKind.Enum
            && (IsUnity(t) || t.ContainingNamespace?.ToDisplayString() == "UnityEngine.InputSystem");

        // Unity's numbers of a touch's phases (UnityEngine.TouchPhase), and the Input System's
        const int PhaseBegan = 0, PhaseMoved = 1, PhaseStationary = 2, PhaseEnded = 3;

        // What is said where a finger's place is asked for in a way the lowering can't send (Identity.Screen sends
        // what `Camera.main` is asked of one)
        const string FingerPlaceAdvice =
            "Convert it with `Camera.main` and keep the result in a local: `Ray ray = Camera.main.ScreenPointToRay(Input.GetTouch(0).position);`. " +
            "Use a finger number written in the code, or `Touchscreen.current.primaryTouch`.";

        // The locals a loop over `Input.touches` names each finger by, with the number the loop counts it by
        readonly Dictionary<ILocalSymbol, string> fingerLoops = new Dictionary<ILocalSymbol, string>(SymbolEqualityComparer.Default);

        // `Input.touchCount`, `Input.touchSupported`, `Input.touches.Length`: what Unity's `Input` says of the screen
        string FingerInput(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            string what = "Input." + symbol.Name;
            switch (symbol.Name)
            {
                case "touchCount":
                {
                    string devices = DevicesHere(m, what);
                    return devices == null ? "default" : FingerHelper("Count") + "(" + devices + ".touchscreen)";
                }
                case "touchSupported":
                {
                    string devices = DevicesHere(m, what);
                    return devices == null ? "default" : devices + ".touchscreen.connected";
                }
                case "touches":
                    return RefuseAt(m, "PCS0510", $"`{what}` can't be used as an array in simulated code. Read one touch with `Input.GetTouch(i)`, or loop over them: `foreach (Touch touch in Input.touches)`.");
                case "multiTouchEnabled":
                    return RefuseAt(m, "PCS0510", $"`{what}` is a setting of this machine, so simulated code can't read it. Simulated code always gets up to ten fingers.");
            }
            return null;
        }

        // `Input.touches.Length`
        string FingerLength(MemberAccessExpressionSyntax m)
        {
            string devices = DevicesHere(m, "Input.touches.Length");
            return devices == null ? "default" : FingerHelper("Count") + "(" + devices + ".touchscreen)";
        }

        // The number a touch the code names is the nth finger by, as Purr writes it: `Input.GetTouch(n)`,
        // `Input.touches[n]`, a local given one, the local a loop over `Input.touches` names each by. Null where
        // `touch` is none (`isTouch` false), or where it can't be read, said.
        string FingerNumber(ExpressionSyntax touch, out bool isTouch)
        {
            isTouch = false;
            touch = Strip(touch);
            var tree = ModelOf(touch);
            if (!IsUnityTouch(tree.GetTypeInfo(touch).Type))
                return null;
            isTouch = true;
            switch (touch)
            {
                case InvocationExpressionSyntax call when tree.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsUnityInput(method.ContainingType) && method.Name == "GetTouch"
                    && call.ArgumentList.Arguments.Count == 1:
                    return Expression(call.ArgumentList.Arguments[0].Expression);
                case ElementAccessExpressionSyntax element when element.ArgumentList.Arguments.Count == 1 && Strip(element.Expression) is MemberAccessExpressionSyntax all
                    && tree.GetSymbolInfo(all).Symbol is IPropertySymbol touches && IsUnityInput(touches.ContainingType) && touches.Name == "touches":
                    return Expression(element.ArgumentList.Arguments[0].Expression);
                case IdentifierNameSyntax _ when tree.GetSymbolInfo(touch).Symbol is ILocalSymbol local:
                    if (fingerLoops.TryGetValue(local, out var counted))
                        return counted;
                    if (FingerLocal(local, out _) is ExpressionSyntax given)
                        return FingerNumber(given, out _);
                    // Said where the local is declared (FingerStatement), once
                    return null;
            }
            RefuseAt(touch, "PCS0510", $"`{Brief(touch)}` isn't a finger read from `Input`. Read it directly (`Input.GetTouch(0).phase`), or through a local (`Touch touch = Input.GetTouch(0);`).");
            return null;
        }

        // A touch's member, read: `Input.GetTouch(0).phase`, `touch.fingerId`, `touch.deltaPosition`
        string FingerMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            string n = FingerNumber(m.Expression, out _);
            if (n == null)
                return "default";
            string what = Brief(m);
            switch (symbol.Name)
            {
                case "fingerId": case "phase": case "deltaPosition":
                {
                    string devices = DevicesHere(m, what);
                    if (devices == null)
                        return "default";
                    string helper = symbol.Name == "fingerId" ? "Slot" : symbol.Name == "phase" ? "Phase" : "Delta";
                    return FingerHelper(helper) + "(" + devices + ".touchscreen, " + n + ")";
                }
                case "position": case "rawPosition":
                {
                    if (!OnThisMachine)
                        return RefuseAt(m, "PCS0510", $"`{what}` is a place on this machine's screen. {FingerPlaceAdvice}");
                    string devices = DevicesHere(m, what);
                    return devices == null ? "default" : FingerHelper("Position") + "(" + devices + ".touchscreen, " + n + ")";
                }
            }
            return RefuseAt(m, "PCS0510", $"`{what}` isn't available in simulated code. Use `phase`, `fingerId`, `deltaPosition` or `position`. To count taps, use a field: `if (touch.phase == TouchPhase.Began) taps++;`.");
        }

        // What is said where a finger is used as a value
        static string FingerValue(SyntaxNode e) =>
            $"`{Brief(e)}` can't be used as a value in simulated code. Read the part you need (`.phase`, `.fingerId`, `.deltaPosition`), or keep the finger in a local: `Touch touch = Input.GetTouch(0);`.";

        // ---- The Input System's touch screen ----

        // The locals a loop over `Touchscreen.current.touches` names each finger by, as Purr's loop names it
        readonly Dictionary<ILocalSymbol, string> systemFingerLoops = new Dictionary<ILocalSymbol, string>(SymbolEqualityComparer.Default);

        // A part of a touch screen or of a finger (Identity.Input, `Part`): the devices' own by the same names. The touch
        // screen's own `press`, `position` and `delta` are its primary touch's, as the Input System has them.
        string FingerPart(MemberAccessExpressionSyntax at, string on, Control of, string name, out Control kind)
        {
            kind = Control.None;
            if (of == Control.Touchscreen)
                switch (name)
                {
                    case "primaryTouch": kind = Control.Touch; return on + ".primaryTouch";
                    case "touches": kind = Control.Touches; return on + ".touches";
                    case "press": case "position": case "delta":
                        return FingerPart(at, on + ".primaryTouch", Control.Touch, name, out kind);
                }
            else
                switch (name)
                {
                    case "press": kind = Control.Button; return on + ".press";
                    case "delta": kind = Control.Vector; return on + ".delta";
                    case "position": case "startPosition": kind = Control.Screen; return on + "." + name;
                    case "touchId": kind = Control.Integer; return on + ".id";
                    case "phase": kind = Control.TouchPhase; return on;
                    case "tapCount": case "startTime": case "pressure": case "radius":
                        RefuseAt(at, "PCS0510", $"A finger's `{name}` isn't available in simulated code. Use `press`, `touchId`, `phase`, `delta`, `position` or `startPosition`. To count taps, use a field: `if (touch.press.wasPressedThisFrame) taps++;`.");
                        return null;
                }
            RefuseAt(at, "PCS0510", $"`{at}` isn't available in simulated code. Use `primaryTouch`, `touches[i]`, or a finger's `press`, `touchId`, `phase`, `delta`, `position` or `startPosition`.");
            return null;
        }

        // A finger's `isInProgress`: whether it touches; the fingers' `Count`: the slots there are
        string FingerControlMember(MemberAccessExpressionSyntax m, string name)
        {
            string on = ControlOf(m.Expression, out var kind);
            if (on == null)
                return "default";
            if (name == "isInProgress" && kind == Control.Touch)
                return on + ".press.pressed";
            if (name == "Count" && kind == Control.Touches)
                return on + ".count";
            return RefuseAt(m, "PCS0510", $"`{m}` isn't available in simulated code. Use a finger's `isInProgress`, or `touches.Count`.");
        }

        // Whether a control is a finger's or a touch screen's (its place is a finger's)
        bool FingerControlOf(ExpressionSyntax control)
        {
            var e = Strip(control);
            for (var m = ModelOf(e); e != null; )
            {
                var type = m.GetTypeInfo(e).Type;
                if (type?.Name == "TouchControl" || type?.Name == "Touchscreen")
                    return true;
                if (e is MemberAccessExpressionSyntax part)
                    e = Strip(part.Expression);
                else if (e is ElementAccessExpressionSyntax element)
                    e = Strip(element.Expression);
                else if (e is IdentifierNameSyntax && m.GetSymbolInfo(e).Symbol is ILocalSymbol local && DeviceNamed(local) is ExpressionSyntax given)
                {
                    e = Strip(given);
                    m = ModelOf(e);
                }
                else
                    return false;
            }
            return false;
        }

        // ---- A finger's place, asked of the camera (Identity.Screen) ----

        // What a finger is to the screen: one whose place can be sampled on the player's machine, by a number written in
        // the code (`Input.GetTouch(0)`, `Input.touches[0]`, a local given one); null for any other
        static bool IsFingersOf(ExpressionSyntax all, CachedModel m) =>
            Strip(all) is MemberAccessExpressionSyntax access && m.GetSymbolInfo(access).Symbol is IPropertySymbol touches && IsUnityInput(touches.ContainingType) && touches.Name == "touches";

        // The number a finger the screen samples is the nth by; null where it isn't one written in the code
        int? FingerScreenNumber(ExpressionSyntax finger, CachedModel m)
        {
            finger = Strip(finger);
            if (finger is IdentifierNameSyntax && m.GetSymbolInfo(finger).Symbol is ILocalSymbol local && IsUnityTouch(local.Type))
                return FingerLocal(local, out _) is ExpressionSyntax given ? FingerScreenNumber(given, ModelOf(given)) : null;
            ExpressionSyntax number = null;
            if (finger is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsUnityInput(method.ContainingType) && method.Name == "GetTouch"
                && call.ArgumentList.Arguments.Count == 1)
                number = call.ArgumentList.Arguments[0].Expression;
            else if (finger is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1 && IsFingersOf(element.Expression, m))
                number = element.ArgumentList.Arguments[0].Expression;
            var constant = number == null ? default : m.GetConstantValue(number);
            return constant.HasValue && constant.Value is int n && n >= 0 && n < 10 ? n : (int?)null;
        }

        // A touch's phase as a value: Unity's number for it
        static string FingerPhaseValue(IFieldSymbol phase) => Convert.ToInt32(phase.ConstantValue).ToString(CultureInfo.InvariantCulture);

        // ---- The functions the reads call, each written once into the output ----

        // `UnityInputTouchCount(screen)`, `UnityInputTouchSlot(screen, n)`, ...: the nth finger on the screen this tick,
        // a finger that went down or up in it among them, the first to touch first
        string FingerHelper(string kind)
        {
            string name = "UnityInputTouch" + kind;
            if (helpers.ContainsKey(name))
                return name;
            const string On = "(screen.touches[{0}].press.pressed || screen.touches[{0}].press.down || screen.touches[{0}].press.up)";
            var text = new StringBuilder();
            switch (kind)
            {
                case "Count":
                    text.Append("// Unity's Input.touchCount: the fingers on the screen this tick, those that touched or lifted in it among them\n");
                    text.Append("int " + name + "(Touchscreen screen)\n{\n    mut var count = 0;\n    foreach (var finger in screen.touches)\n    {\n");
                    text.Append("        if (finger.press.pressed || finger.press.down || finger.press.up) count += 1;\n    }\n    return count;\n}\n");
                    break;
                case "Slot":
                    text.Append("// Unity's Input.GetTouch(n): the slot of the nth finger on the screen this tick, the first to touch first (by its\n");
                    text.Append("// touch id); -1 past the last. Its slot is the finger's fingerId: the same while it touches, given again after.\n");
                    text.Append("// A finger seen lifting has left its slot, id and all, so it comes after the fingers still on the screen, by slot.\n");
                    text.Append("int " + name + "(Touchscreen screen, int n)\n{\n");
                    text.Append("    for (int slot = 0; slot < screen.touches.count; slot++)\n    {\n");
                    text.Append("        if (!" + string.Format(CultureInfo.InvariantCulture, On, "slot") + ") continue;\n");
                    text.Append("        int first = screen.touches[slot].id != 0 ? screen.touches[slot].id : 2147483647;\n");
                    text.Append("        mut var before = 0;\n");
                    text.Append("        for (int other = 0; other < screen.touches.count; other++)\n        {\n");
                    text.Append("            if (!" + string.Format(CultureInfo.InvariantCulture, On, "other") + ") continue;\n");
                    text.Append("            int touched = screen.touches[other].id != 0 ? screen.touches[other].id : 2147483647;\n");
                    text.Append("            if (touched < first || touched == first && other < slot) before += 1;\n        }\n");
                    text.Append("        if (before == n) return slot;\n    }\n    return -1;\n}\n");
                    break;
                case "Phase":
                    FingerHelper("Slot");
                    text.Append("// A finger's TouchPhase as Unity numbers it: Began as it touched, Ended as it lifted (Began where it did both in the\n");
                    text.Append("// tick), Moved, or Stationary; Stationary past the last finger. The simulation's devices lift a finger the system took\n");
                    text.Append("// away (Canceled in Unity) as any other.\n");
                    text.Append("int " + name + "(Touchscreen screen, int n)\n{\n    int slot = UnityInputTouchSlot(screen, n);\n");
                    text.Append("    if (slot < 0) return " + PhaseStationary + ";\n");
                    text.Append("    if (screen.touches[slot].press.down) return " + PhaseBegan + ";\n");
                    text.Append("    if (screen.touches[slot].press.up) return " + PhaseEnded + ";\n");
                    text.Append("    if (screen.touches[slot].delta.x != 0.0 || screen.touches[slot].delta.y != 0.0) return " + PhaseMoved + ";\n");
                    text.Append("    return " + PhaseStationary + ";\n}\n");
                    break;
                case "Delta":
                case "Position":
                {
                    FingerHelper("Slot");
                    string part = kind == "Delta" ? "delta" : "position";
                    text.Append(kind == "Delta"
                        ? "// A finger's deltaPosition: what it moved on the screen since the last tick, in pixels; none past the last finger\n"
                        : "// A finger's position on this machine's screen, for what only shows; none past the last finger\n");
                    text.Append("float2 " + name + "(Touchscreen screen, int n)\n{\n    int slot = UnityInputTouchSlot(screen, n);\n");
                    text.Append("    return slot < 0 ? float2(0.0, 0.0) : screen.touches[slot]." + part + ";\n}\n");
                    break;
                }
                case "SystemPhase":
                    text.Append("// A finger's phase as the Input System numbers it (UnityEngine.InputSystem.TouchPhase): Began as it touched, Ended as it\n");
                    text.Append("// lifted (Began where it did both in the tick), Moved, Stationary, or None where no finger is there\n");
                    text.Append("int " + name + "(Touch finger)\n{\n");
                    text.Append("    if (finger.press.down) return 1;\n    if (finger.press.up) return 3;\n    if (!finger.press.pressed) return 0;\n");
                    text.Append("    if (finger.delta.x != 0.0 || finger.delta.y != 0.0) return 2;\n    return 5;\n}\n");
                    break;
            }
            helpers[name] = text.ToString();
            return name;
        }

        // ---- A local that names a finger, and a loop over them ----

        // What a local of Unity's Touch was given (`Touch touch = Input.GetTouch(0);`, `var touch = Input.touches[i];`),
        // where that is all it is ever given and the number it names the finger by stays while the local does: it is
        // a name for that finger. Null for any other, with why in `why`.
        ExpressionSyntax FingerLocal(ILocalSymbol local, out string why)
        {
            why = null;
            if (!IsUnityTouch(local.Type) || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared) || declared.Initializer == null
                || !(declared.Parent?.Parent is LocalDeclarationStatementSyntax statement))
                return null;
            var tree = ModelOf(declared);
            var given = Strip(declared.Initializer.Value);
            ExpressionSyntax number = null;
            if (given is InvocationExpressionSyntax call && tree.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsUnityInput(method.ContainingType) && method.Name == "GetTouch"
                && call.ArgumentList.Arguments.Count == 1)
                number = call.ArgumentList.Arguments[0].Expression;
            else if (given is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1 && Strip(element.Expression) is MemberAccessExpressionSyntax all
                && tree.GetSymbolInfo(all).Symbol is IPropertySymbol touches && IsUnityInput(touches.ContainingType) && touches.Name == "touches")
                number = element.ArgumentList.Arguments[0].Expression;
            if (number == null)
            {
                why = $"`{local.Name}` is given `{Brief(given)}`, which isn't a finger read from `Input`. Write `Touch {local.Name} = Input.GetTouch(0);`.";
                return null;
            }
            // The block the local lives in: nothing there gives the local another finger, or its number another value
            var scope = statement.Parent ?? statement;
            if (AssignedIn(scope, local, tree))
            {
                why = $"`{local.Name}` is given another finger later. Set it once, where it's declared, and use a second local for the other finger.";
                return null;
            }
            var numberSymbol = tree.GetSymbolInfo(Strip(number)).Symbol;
            if (!tree.GetConstantValue(number).HasValue && !(Strip(number) is IdentifierNameSyntax && (numberSymbol is ILocalSymbol || numberSymbol is IParameterSymbol) && !AssignedIn(scope, numberSymbol, tree)))
            {
                why = $"`{local.Name}` uses `{Brief(number)}`, which changes while `{local.Name}` is in use. Use a loop index (`Touch {local.Name} = Input.GetTouch(i);` in `for (int i = 0; i < Input.touchCount; i++)`) or a number.";
                return null;
            }
            return given;
        }

        // Whether code in `scope` gives `symbol` a value: an assignment, `++`, `--`, or a `ref` or `out` argument
        static bool AssignedIn(SyntaxNode scope, ISymbol symbol, CachedModel tree)
        {
            foreach (var node in scope.DescendantNodes())
            {
                ExpressionSyntax target = node switch
                {
                    AssignmentExpressionSyntax set => set.Left,
                    PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression) => u.Operand,
                    PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression) => u.Operand,
                    ArgumentSyntax a when !a.RefKindKeyword.IsKind(SyntaxKind.None) && !a.RefKindKeyword.IsKind(SyntaxKind.InKeyword) => a.Expression,
                    _ => null,
                };
                if (target != null && Strip(target) is IdentifierNameSyntax id && Same(tree.GetSymbolInfo(id).Symbol, symbol))
                    return true;
            }
            return false;
        }

        // `Touch touch = Input.GetTouch(0);` declares nothing the simulation keeps: its reads are the finger's. Said
        // here where the local can't be a name for one.
        bool FingerStatement(StatementSyntax s)
        {
            // `touch = Input.GetTouch(1);` of a local refused where it is declared: nothing more is said
            if (s is ExpressionStatementSyntax x && x.Expression is AssignmentExpressionSyntax set && Strip(set.Left) is IdentifierNameSyntax id
                && model.GetSymbolInfo(id).Symbol is ILocalSymbol again && IsUnityTouch(again.Type))
                return true;
            if (!(s is LocalDeclarationStatementSyntax d) || d.Declaration.Variables.Count != 1 || !(model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol local)
                || !IsUnityTouch(local.Type))
                return false;
            if (FingerLocal(local, out var why) == null)
                Report(d.Declaration.Variables[0].Identifier, "PCS0510", why ?? $"`{local.Name}` needs a finger where it's declared: `Touch {local.Name} = Input.GetTouch(0);`.");
            return true;
        }

        // `foreach (Touch touch in Input.touches)`: a loop that counts the fingers there are, `touch` the nth; and
        // `foreach (var touch in Touchscreen.current.touches)`, Purr's own loop over the slots
        bool FingerLoop(ForEachStatementSyntax loop, int depth)
        {
            if (code == null || !(model.GetDeclaredSymbol(loop) is ILocalSymbol finger))
                return false;
            if (model.GetTypeInfo(loop.Expression).Type is INamedTypeSymbol slots && slots.Name == "ReadOnlyArray" && InInputSystem(slots)
                && slots.TypeArguments.Length == 1 && slots.TypeArguments[0].Name == "TouchControl")
            {
                string on = ControlOf(loop.Expression, out var kind);
                if (on == null || kind != Control.Touches)
                    return true;
                string name = FreshName(loop, loop.Identifier.ValueText);
                systemFingerLoops[finger] = name;
                Embedded("foreach (var " + name + " in " + on + ")", loop.Statement, depth);
                systemFingerLoops.Remove(finger);
                return true;
            }
            if (!(Strip(loop.Expression) is MemberAccessExpressionSyntax all) || !(model.GetSymbolInfo(all).Symbol is IPropertySymbol touches)
                || !IsUnityInput(touches.ContainingType) || touches.Name != "touches")
                return false;
            string devices = DevicesHere(all, "Input.touches");
            if (devices == null)
                return true;
            string n = FreshName(loop, loop.Identifier.ValueText + "Number");
            fingerLoops[finger] = n;
            Embedded("for (int " + n + " = 0; " + n + " < " + FingerHelper("Count") + "(" + devices + ".touchscreen); " + n + "++)", loop.Statement, depth);
            fingerLoops.Remove(finger);
            return true;
        }
    }
}
