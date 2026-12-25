// The match's own time scale. The simulation's code sets it, `Match.timeScale = 0;` in a
// [Command] a pause button sends, and every machine pauses or slows with it: it is match state. Unity's own
// `Time.timeScale` is this machine's alone, which the framework never writes (the runner ticks from unscaled time,
// PurrRunner.cs).
//
// All of it is purrc's, the same for every frontend, and what is lowered here is lowered alike
// whether or not a game sets the scale: purrc has the scale's state and its work only in a program that sets it.
//
// - `Match.deltaTime`, `Match.time` and `Match.fixedTime` are `delta`, `now` and `stepNow` of Purr's `Time`, and the
//   unscaled ones its `dt` and `t` (Identity.Code, MatchClockMember). A `Time` says which side of the fixed step its
//   code is on, so a method called from both reads the right one from each.
// - The scale itself is the singleton `Time.Scale`, which a method that reads or sets it is handed as a class's statics
//   are (Identity.Statics), under one key (`ScaleKey`).
// - A method that follows the fixed step (`FollowsFixedStep`) is `[FixedStep]`: it runs in the ticks that have it.
// - `WaitForSeconds`, `Invoke`, `InvokeRepeating` and `Destroy(o, t)` are `Wait.Seconds`, which follows the scale;
//   `WaitForSecondsRealtime` is `Wait.UnscaledSeconds`, and `WaitForFixedUpdate` `Wait.Steps(1)` (Identity.Clock).
using System;
using System.Globalization;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string ScaleSingleton = "Time.Scale", ScaleSet = "Time.SetScale", ScaleName = "TimeScale";

        // The match's scale as the simulation's code spells it: `Match.timeScale`, on `PurrNet.Cheetah.Match`.
        // The one place the spelling is known, with `TimeScaleSaid`, which every message names it by.
        static bool IsTimeScale(ISymbol symbol) => symbol != null && symbol.IsStatic && (symbol.Name == "timeScale" || symbol.Name == "TimeScale") && IsPurr(symbol.ContainingType, "Match");

        string TimeScaleSaid => IsGodotHost ? "Match.TimeScale" : "Match.timeScale";

        // The key the scale's singleton has among a method's statics
        INamedTypeSymbol scaleKey;
        INamedTypeSymbol ScaleKey => scaleKey ??= compilation.GetTypeByMetadataName("PurrNet.Cheetah.Match");
        bool IsScaleKey(INamedTypeSymbol owner) => scaleKey != null && Same(owner, scaleKey);

        // A set worked out as the game runs has been said to be held to 1 (PCS0942, once a game)
        bool heldSaid;

        // A member of the match's clock, as the study meets it (Facts.Member): the scale, or Purr's Time for any other
        void ClockUse(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!IsTimeScale(symbol))
            {
                f.UsesTick = true;
                return;
            }
            var use = IsWritten(node) && !(f.Local && !f.Match) ? Access.Write : Access.Read; // (a view's set is refused where it is lowered)
            f.Statics[ScaleKey] = f.Statics.TryGetValue(ScaleKey, out var had) ? Max(had, use) : use;
        }

        // Whether a method follows the fixed step: it runs only in the ticks that have it, as Unity's FixedUpdate runs
        // only in the frames that have a physics step, and its `Match.deltaTime` is the step's length. The one place
        // that decides it: a [Simulate] method named FixedUpdate, today. Any other [Simulate] method runs every tick,
        // with `Match.deltaTime` the tick's length times the scale.
        static bool FollowsFixedStep(IMethodSymbol method) => method != null && Has(method, "Simulate") && method.Name == "FixedUpdate";

        // The line before a system that follows it
        void FixedStepMark(IMethodSymbol method, string kind)
        {
            if (kind == "system" && FollowsFixedStep(method))
                Line(0, "[FixedStep]");
        }

        // The name the current method has the scale's singleton under. Where the study didn't hand it (a method learned
        // as it is written), it is learned now and settled, as a static is (MatchStatic).
        string TimeScaleName(Access use)
        {
            if (code.StaticsNames.TryGetValue(ScaleKey, out var name) && code.Statics[ScaleKey] >= use)
                return name;
            code.Statics[ScaleKey] = use;
            Settle();
            return code.StaticsNames[ScaleKey];
        }

        // ---- What the code reads ----

        string TimeScaleRead(SyntaxNode at)
        {
            if (at is ExpressionSyntax e && IsWritten(e))
                return RefuseAt(at, "PCS0516", $"Set `{TimeScaleSaid}` in its own statement, with `=`, `+=`, `-=`, `*=` or `/=`: `{TimeScaleSaid} = 0;` pauses the match, `{TimeScaleSaid} = 1;` resumes it.");
            if (code == null)
                return RefuseAt(at, "PCS0516", $"`{TimeScaleSaid}` can only be read in a method. Move this into one, out of the property, operator or constant.");
            return TimeScaleName(Access.Read) + ".value";
        }

        // ---- What the code sets ----

        // A choice between constants from 0 to 1 (`paused ? 0f : 1f`), which nothing holds back
        bool WithinTheScale(ExpressionSyntax value)
        {
            value = Strip(value);
            if (value is ConditionalExpressionSyntax either)
                return WithinTheScale(either.WhenTrue) && WithinTheScale(either.WhenFalse);
            var known = model.GetConstantValue(value);
            return known.HasValue && known.Value is IConvertible number && !(known.Value is string)
                && Convert.ToDouble(number, CultureInfo.InvariantCulture) is >= 0 and <= 1;
        }

        // `Match.timeScale = value;`: the match's scale, which purrc repairs as Unity repairs its own (Time.SetScale).
        // Null where the assignment is no set of the scale.
        string TimeScaleSet(AssignmentExpressionSyntax a)
        {
            var target = Strip(a.Left);
            if (!IsTimeScale(model.GetSymbolInfo(target).Symbol))
                return null;
            if (code != null && code.Local)
                return RefuseAt(a, "PCS0516", $"A [View] method can't change `{TimeScaleSaid}`. Set it in a [Simulate], [On<T>] or [Command] method. To change only this machine's time, set {(IsGodotHost ? "`Engine.TimeScale` in a plain node" : "`UnityEngine.Time.timeScale` in a MonoBehaviour")}.");
            if (code == null)
                return RefuseAt(a, "PCS0516", $"`{TimeScaleSaid}` can only be set in a method. Move this into one, out of the property, operator or constant.");
            string op = a.IsKind(SyntaxKind.SimpleAssignmentExpression) ? "" : a.IsKind(SyntaxKind.AddAssignmentExpression) ? "+" : a.IsKind(SyntaxKind.SubtractAssignmentExpression) ? "-"
                : a.IsKind(SyntaxKind.MultiplyAssignmentExpression) ? "*" : a.IsKind(SyntaxKind.DivideAssignmentExpression) ? "/" : null;
            if (op == null || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0516", $"Set `{TimeScaleSaid}` in its own statement, with `=`, `+=`, `-=`, `*=` or `/=`: `{TimeScaleSaid} = 0;` pauses the match, `{TimeScaleSaid} = 1;` resumes it.");
            var known = op.Length == 0 ? model.GetConstantValue(a.Right) : default;
            if (known.HasValue && known.Value is IConvertible number && !(known.Value is string))
            {
                double value = Convert.ToDouble(number, CultureInfo.InvariantCulture);
                if (double.IsNaN(value) || value < 0 || double.IsInfinity(value))
                    return RefuseAt(a.Right, "PCS0516", $"`{TimeScaleSaid}` can't be {(double.IsNaN(value) ? "NaN" : double.IsInfinity(value) ? "infinite" : "less than 0")}. Use 0 to pause, 1 for normal speed, or a number between to slow down.");
                if (value > 1)
                    return RefuseAt(a.Right, "PCS0516", $"`{TimeScaleSaid}` can't be more than 1 yet. Use 0 to pause, 1 for normal speed, or a number between to slow down.");
            }
            else if (!heldSaid && !(op.Length == 0 && WithinTheScale(a.Right)))
            {
                heldSaid = true;
                Report(a, "PCS0942", $"`{TimeScaleSaid}` can't go above 1 yet, so a higher value becomes 1. A negative, NaN or infinite value is ignored. To go faster, keep a multiplier in your own field and multiply speeds by it.");
            }
            string scale = TimeScaleName(Access.Write), wanted = Expression(a.Right);
            if (op.Length > 0)
                wanted = scale + ".value " + op + " " + Operand(a.Right, wanted);
            Changes(a.Left, scale + ".value");
            return ScaleSet + "(" + scale + ", " + wanted + ", \"" + TimeScaleSaid + "\")";
        }
    }
}
