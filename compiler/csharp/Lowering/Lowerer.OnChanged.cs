// Reactive field-change handlers: `[OnChanged(nameof(heat))] void OnHeatChanged(float oldValue, float newValue)`.
//
// Validates field existence, watchability, static/instance parity, and exact method parameter signature inside the
// Roslyn Analyzer + lowering (`PCS0555`), then lowers:
//   - match-side `[OnChanged(nameof(field))]` -> `event(Changed<Owner.field> purrChange)` with `oldValue`/`newValue`
//     bound as locals at the top of the handler body;
//   - instance `[OnChanged(nameof(field)), Local]` (and optional `[Verified]`) -> `[Embed]` tap + plain-C# dispatch
//     through Unity's weaver (`IdentityWeaver.Views.cs` / `PurrViews.cs`) and Godot C#'s `PurrGodotBridge`.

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
        sealed class OnChangedInfo
        {
            public ISymbol Field;
            public ITypeSymbol FieldType;
            public INamedTypeSymbol Owner;
            public bool IsStatic;
            public string PurrEventName;
            public readonly List<IParameterSymbol> ValueParams = new List<IParameterSymbol>();
        }

        OnChangedInfo activeOnChanged;

        static bool IsOnChangedUnwatchable(ITypeSymbol type)
        {
            if (type == null || type.TypeKind == TypeKind.Error) return true;
            if (type.SpecialType == SpecialType.System_String) return true;
            if (type is IArrayTypeSymbol) return true;
            if (IsShared(type) || HoldsText(type)) return true;
            if (type is INamedTypeSymbol named)
            {
                if (IsPurr(named, "Grid") || IsPurr(named, "Query") || IsPurr(named, "World")
                    || IsPurr(named, "Time") || IsPurr(named, "Session") || IsPurr(named, "Devices")
                    || IsPurr(named, "ViewTime") || IsPurr(named, "PurrAnimator")
                    || IsPurr(named, "PurrRigidbody") || IsPurr(named, "PurrRigidbody2D") || IsPurr(named, "PurrWheelCollider") || IsPurr(named, "PurrCar") || IsAgent(named)
                    || IsPurr(named, "PurrMesh") || IsPurr(named, "NavMesh") || IsPurr(named, "NavPath"))
                    return true;
                if (named.TypeKind == TypeKind.Struct && !IsPurrApi(named) && !IsUnity(named) && !IsGodot(named))
                {
                    foreach (var f in named.GetMembers().OfType<IFieldSymbol>())
                    {
                        if (!f.IsStatic && IsOnChangedUnwatchable(f.Type))
                            return true;
                    }
                }
            }
            return false;
        }

        bool IsOnChangedInjectedOnlyParam(IParameterSymbol p, ITypeSymbol fieldType, bool local)
        {
            if (Same(p.Type, fieldType))
                return false;
            if (local)
            {
                if (p.RefKind == RefKind.In || p.RefKind == RefKind.None)
                {
                    if (IsIdentity(p.Type) || IsViewOwn(p.Type)) return true;
                    if (p.Type is INamedTypeSymbol en && IsEntityType(en)) return true;
                    if (p.Type.IsValueType && (IsComponent(p.Type) || IsSingleton(p.Type))) return true;
                }
                return false;
            }
            if (IsPurr(p.Type, "World") || IsPurr(p.Type, "Time") || IsPurr(p.Type, "Session")
                || IsPurr(p.Type, "Devices") || IsPurr(p.Type, "ViewTime") || IsChunkStruct(p.Type))
                return true;
            if (p.Type is INamedTypeSymbol q && IsPurr(q, "Query")) return true;
            if (IsIdentity(p.Type) || IsOwnParameter(p)) return true;
            if (p.Type.IsValueType && IsMarked(p.Type) && !IsRow(p.Type)) return true;
            if (p.Type is INamedTypeSymbol named && IsPurrApi(named) && named.IsValueType && !IsPurr(named, "PlayerID") && !IsEntityType(named))
                return true;
            return false;
        }

        static ISymbol FindOnChangedMember(INamedTypeSymbol type, string name, bool isStatic, out INamedTypeSymbol owner)
        {
            owner = null;
            if (isStatic)
            {
                foreach (var m in type.GetMembers(name))
                {
                    if (m is IFieldSymbol f && f.IsStatic && !f.IsConst)
                    {
                        owner = type;
                        return f;
                    }
                    if (m is IPropertySymbol p && p.IsStatic && p.GetMethod != null && p.SetMethod != null && IsAutoProperty(p))
                    {
                        owner = type;
                        return p;
                    }
                }
                return null;
            }
            for (var at = type; at != null && IsIdentity(at); at = at.BaseType)
            {
                foreach (var m in at.GetMembers(name))
                {
                    if (m is IFieldSymbol f && !f.IsStatic && !f.IsConst)
                    {
                        owner = at;
                        return f;
                    }
                    if (m is IPropertySymbol p && !p.IsStatic && p.GetMethod != null && p.SetMethod != null && IsAutoProperty(p))
                    {
                        owner = at;
                        return p;
                    }
                }
            }
            return null;
        }

        OnChangedInfo ResolveOnChanged(MethodDeclarationSyntax syntax, IMethodSymbol method, bool report)
        {
            var attr = Attribute(method, "OnChanged");
            if (attr == null)
                return null;
            var at = attr.ApplicationSyntaxReference?.GetSyntax() ?? (SyntaxNode)syntax;
            var ownerType = method.ContainingType;
            if (!IsIdentity(ownerType))
            {
                if (report)
                    Report(at, "PCS0555", $"`{method.Name}` has [OnChanged], so it must be in a simulated class (a SimulatedIdentity, or a simulated Godot node).");
                return null;
            }
            if (Has(method, "Verified") && !Has(method, "Local"))
            {
                if (report)
                    Report(at, "PCS0555", $"[Verified] on `{method.Name}` needs [Local]: `[OnChanged(...), Local, Verified]`.");
                return null;
            }
            string fieldName = attr.ConstructorArguments.Length == 1 && attr.ConstructorArguments[0].Value is string s ? s : null;
            if (string.IsNullOrWhiteSpace(fieldName))
            {
                if (report)
                    Report(at, "PCS0555", $"[OnChanged] on `{method.Name}` needs a field name: `[OnChanged(nameof(heat))]`.");
                return null;
            }

            var member = FindOnChangedMember(ownerType, fieldName, method.IsStatic, out var declaringOwner);
            // With explicit component bindings a static listener can select the changed entity.
            if (member == null && method.IsStatic && method.Parameters.Any(p =>
                IsIdentity(p.Type) || IsOwnParameter(p) || p.Type.IsValueType && IsComponent(p.Type)))
                member = FindOnChangedMember(ownerType, fieldName, false, out declaringOwner);
            if (member == null)
            {
                if (report)
                {
                    var opposite = FindOnChangedMember(ownerType, fieldName, !method.IsStatic, out _);
                    if (opposite != null)
                        Report(at, "PCS0555", $"`{method.Name}` must {(method.IsStatic ? "not be" : "be")} static, because `{fieldName}` is {(method.IsStatic ? "an instance" : "a static")} field. {(method.IsStatic ? "Remove" : "Add")} `static`.");
                    else
                        Report(at, "PCS0555", $"`{ownerType.Name}` has no {(method.IsStatic ? "static " : "")}field named `{fieldName}`. Fix the name in [OnChanged] on `{method.Name}`.");
                }
                return null;
            }

            var fieldType = member is IFieldSymbol fs ? fs.Type : ((IPropertySymbol)member).Type;
            if (Has(member, "Local"))
            {
                if (report)
                    Report(at, "PCS0555", $"[OnChanged] can't watch `{fieldName}`, because it's [Local]. Watch a simulated field.");
                return null;
            }
            if (member is IFieldSymbol ro && ro.IsReadOnly)
            {
                if (report)
                    Report(at, "PCS0555", $"[OnChanged] can't watch `{fieldName}`, because it's `readonly`. Watch a field that can change.");
                return null;
            }
            if (!member.IsStatic)
            {
                string fk = FieldKind(member, fieldType, report: false);
                if (fk != "state")
                {
                    if (report)
                        Report(at, "PCS0555", $"[OnChanged] can't watch `{fieldName}`, because it isn't simulated state.");
                    return null;
                }
            }
            if (IsOnChangedUnwatchable(fieldType))
            {
                if (report)
                    Report(at, "PCS0555", $"[OnChanged] can't watch `{fieldName}`, which is a `{fieldType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}`. Use a number, `bool`, enum, vector, reference, or a struct without text or collections.");
                return null;
            }

            bool isLocal = Has(method, "Local");
            var valueParams = new List<IParameterSymbol>();
            string typeDisplay = fieldType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            bool seenInjected = false;
            for (int i = 0; i < method.Parameters.Length; i++)
            {
                var p = method.Parameters[i];
                var pNode = syntax != null && i < syntax.ParameterList.Parameters.Count
                    ? (SyntaxNode)syntax.ParameterList.Parameters[i]
                    : (SyntaxNode)syntax ?? at;
                if (!seenInjected && Same(p.Type, fieldType) && valueParams.Count < 2)
                {
                    if (p.RefKind == RefKind.Ref || p.RefKind == RefKind.Out)
                    {
                        if (report)
                            Report(pNode, "PCS0555", $"`{p.Name}` can't be `{(p.RefKind == RefKind.Ref ? "ref" : "out")}` in an [OnChanged] method. Use `{typeDisplay} {p.Name}`.");
                        return null;
                    }
                    valueParams.Add(p);
                    continue;
                }
                if (IsOnChangedInjectedOnlyParam(p, fieldType, isLocal))
                {
                    seenInjected = true;
                    continue;
                }
                if (report)
                {
                    if (!seenInjected && valueParams.Count >= 2 && Same(p.Type, fieldType))
                    {
                        Report(pNode, "PCS0555", $"`{method.Name}` takes too many values for [OnChanged]. Use `({typeDisplay} oldValue, {typeDisplay} newValue)`.");
                    }
                    else
                    {
                        Report(pNode, "PCS0555", $"`{p.Name}` must be a `{typeDisplay}`, like the watched field `{fieldName}`. Use `{typeDisplay} {p.Name}`.");
                    }
                }
                return null;
            }
            if (report && isLocal && syntax != null)
                UnshownChange(method, member, fieldType, valueParams, syntax.ParameterList.Parameters.FirstOrDefault());

            string purrOwner;
            if (member.IsStatic)
            {
                RecordOf(declaringOwner).Kept.Add(member);
                purrOwner = Outside(() => StaticsType(declaringOwner));
            }
            else
            {
                purrOwner = Outside(() => ComponentName(declaringOwner));
            }
            string purrField = member.Name;
            var info = new OnChangedInfo
            {
                Field = member,
                FieldType = fieldType,
                Owner = declaringOwner,
                IsStatic = member.IsStatic,
                PurrEventName = $"Changed<{purrOwner}.{purrField}>",
            };
            info.ValueParams.AddRange(valueParams);
            return info;
        }

        void OnChangedPrelude(int depth)
        {
            if (activeOnChanged == null || activeOnChanged.ValueParams.Count == 0)
                return;
            var vp = activeOnChanged.ValueParams;
            if (vp.Count == 1)
            {
                var p0 = vp[0];
                var at = p0.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() ?? (SyntaxNode)code?.Syntax;
                Line(depth, TypeName(p0.Type, at) + " " + p0.Name + " = purrChange.value;");
            }
            else if (vp.Count == 2)
            {
                var p0 = vp[0];
                var p1 = vp[1];
                var at0 = p0.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() ?? (SyntaxNode)code?.Syntax;
                var at1 = p1.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() ?? (SyntaxNode)code?.Syntax;
                Line(depth, TypeName(p0.Type, at0) + " " + p0.Name + " = purrChange.old;");
                Line(depth, TypeName(p1.Type, at1) + " " + p1.Name + " = purrChange.value;");
            }
        }
    }
}
