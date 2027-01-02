// Data: components, singletons, events, inputs, scenes and structs, their fields, methods, properties and operators;
// enums, constants, assets and the game's settings.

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
        // Attributes the C# spelling uses to say what something is: they're lowered into Purr's own words, not copied.
        static readonly HashSet<string> Spelling = new HashSet<string>(StringComparer.Ordinal)
        {
            "SimulateAttribute", "OnAttribute", "OnChangedAttribute", "ViewAttribute", "CommandAttribute",
            "WithAttribute", "WithoutAttribute", "WithOwnershipAttribute", "WithoutOwnershipAttribute", "DefaultAttribute",
            "LocalAttribute", "VerifiedAttribute", "PreviousAttribute", "SenderAttribute", "SettingsAttribute", "AssetAttribute",
            "LengthAttribute", "NativeAttribute", "DevAttribute", "WorkerAttribute", "ShouldPredictAttribute",
        };

        // ---- Settings ----

        void Settings()
        {
            foreach (var attribute in compilation.Assembly.GetAttributes().Where(a => a.AttributeClass?.Name == "SettingsAttribute" && InNamespace(a.AttributeClass, "PurrNet.Cheetah")))
            {
                var attrSyntax = attribute.ApplicationSyntaxReference?.GetSyntax() as AttributeSyntax;
                foreach (var setting in attribute.NamedArguments.Where(s => s.Key == "authenticator"))
                    Authenticator(setting.Value.Value as INamedTypeSymbol, attrSyntax);
                var settings = attribute.NamedArguments.Where(s => s.Key != "authenticator").ToArray();
                // The project's settings give way to an attribute whatever it sets, so an authenticator alone is written as
                // the block it is, an empty one (compiler/cli/unity_match.inc, Godot's purr_build_csharp.gd)
                From(attrSyntax);
                Line(0, "settings");
                Line(0, "{");
                foreach (var setting in settings)
                {
                    var argSyntax = attrSyntax?.ArgumentList?.Arguments.FirstOrDefault(
                        a => a.NameEquals?.Name.Identifier.ValueText == setting.Key);
                    From(argSyntax ?? (SyntaxNode)attrSyntax);
                    Line(1, setting.Key + " = " + Constant(setting.Value) + ";");
                }
                From(attrSyntax);
                Line(0, "}");
            }
        }

        // The game's own check of who joins (PurrNet.Cheetah.Authentication.cs): plain C# that the package runs, and
        // nothing of the simulation's. What it can't run is said here, where it's named
        void Authenticator(INamedTypeSymbol type, SyntaxNode at)
        {
            if (type == null)
                return;
            var from = type;
            while (from != null && !(from.Name == "MatchAuthenticator" && from.IsGenericType && InNamespace(from, "PurrNet.Cheetah")))
                from = from.BaseType;
            string why = from == null ? "isn't a MatchAuthenticator. Derive it from `MatchAuthenticator<T>`, where T is what the joining machine sends, like `MatchAuthenticator<string>`"
                : type.IsAbstract ? "is abstract. Name a class that implements both methods"
                : type.IsUnboundGenericType || type.IsGenericType ? "is generic. Name a class that derives from it with the type filled in"
                : !type.InstanceConstructors.Any(c => c.Parameters.Length == 0) ? "needs a constructor without parameters"
                : null;
            if (why != null)
                Report(at, "PCS0596", $"the setting `authenticator` names `{type.Name}`, which {why}");
        }

        // ---- Structs ----

        // Those written already: a partial one is written once, from every part
        readonly HashSet<ISymbol> dataWritten = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // A struct, or a class of the game's own data, which is written as one (Lowerer.Data.cs)
        void Data(TypeDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            bool data = syntax is ClassDeclarationSyntax;
            // A class of a closed hierarchy is its family's struct (Lowerer.Values.Hierarchy.cs)
            if (data && KeptFamily(symbol) is Family family)
            {
                FamilyData(family);
                return;
            }
            if (!dataWritten.Add(symbol))
                return;
            var parts = DeclarationsInOrder(symbol);
            var outer = model;
            model = ModelOf((syntax = parts[0]).SyntaxTree);
            // (what a struct in parts does is written once code names it: Lowerer.Parts.cs)
            bool onDemand = !data && InParts(symbol);
            string kind = Kind(symbol);
            bool local = Has(symbol, "Local");
            if (local && kind != "component" && kind != "singleton" && kind != "event" && kind != "scene")
                Report(syntax.Identifier, "PCS0002", $"[Local] can't be used on a {kind}. Use it on a singleton, event or scene, or on a field of a component or singleton.");
            // A component is this machine's by the entity it's on, not by its declaration: one type serves both worlds
            if (local && kind == "component")
            {
                Report(syntax.Identifier, "PCS0037", $"Remove [Local] from the component `{symbol.Name}`. To make a local one, use `Local.Spawn(new {symbol.Name} {{ ... }})`. To make one field local, put [Local] on that field.");
                local = false;
            }

            var fields = MembersInOrder(symbol).OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst && !f.IsImplicitlyDeclared).ToList();
            var autoProperties = MembersInOrder(symbol).OfType<IPropertySymbol>().Where(IsAutoProperty).ToList();
            foreach (var constructor in parts.SelectMany(part => part.Members).OfType<ConstructorDeclarationSyntax>())
            {
                // C# 10's parameterless constructor is what lets fields have initializers: those are what `new` starts with.
                if (constructor.ParameterList.Parameters.Count == 0 && (constructor.Body == null || constructor.Body.Statements.Count == 0) && constructor.ExpressionBody == null)
                    continue;
                if (constructor.Modifiers.Any(m => m.IsKind(SyntaxKind.StaticKeyword)))
                    continue;
                // One that only sets fields from what it is handed is a function that makes the value (Lowerer.Small.cs)
                if (ModelOf(constructor).GetDeclaredSymbol(constructor) is IMethodSymbol made && MakerOf(made) is MadeBy maker)
                {
                    if (constructor.ParameterList.Parameters.Count == 0)
                        Report(constructor.Identifier, "PCS0003", $"The constructor of `{symbol.Name}` takes no parameters, so it has to be empty in simulated code. Set starting values where the fields are declared: `{StartingValue(constructor)}`.");
                    else if (maker.Why != null && !onDemand) // (said where it's used)
                        Report(constructor.Identifier, "PCS0003", $"The constructor of `{symbol.Name}` {maker.Why}. {MakerAdvice} Use `new {symbol.Name} {{ ... }}` instead.");
                    continue;
                }
                Report(constructor.Identifier, "PCS0003", data
                    ? $"`{symbol.Name}` can't have a constructor. Set defaults on its fields (`public int count = 1;`) and the rest with `new {symbol.Name} {{ ... }}`."
                    : $"`{symbol.Name}` can't have a constructor. Set defaults with [Default(...)] and the rest with `new {symbol.Name} {{ ... }}`.");
            }
            foreach (var staticField in symbol.GetMembers().OfType<IFieldSymbol>().Where(f => f.IsStatic && !f.IsConst && !f.IsReadOnly && !f.IsImplicitlyDeclared))
                Report(staticField.Locations[0], "PCS0020", $"`{staticField.Name}` is a mutable static field, which isn't supported in simulated code. Move it into an `ISingleton` struct.");

            Declare(symbol, syntax, syntax.Identifier);
            if (!data)
                PlainValue(space.Length == 0 ? symbol.Name : space + "." + symbol.Name);
            var header = new StringBuilder();
            header.Append(PassedAttributes(symbol));
            if (local)
                header.Append("local ");
            header.Append(kind).Append(' ').Append(symbol.Name).Append(TypeParameters(symbol.TypeParameters, syntax));
            // C# asks for Equals and GetHashCode beside an `==` operator; Purr's `==` is the operator alone. And a partial method
            // is refused where it's called, or does nothing.
            var members = parts.SelectMany(part => part.Members).Where(m => m is MethodDeclarationSyntax method && !IsPartial(method, kind) && (!IsObjectOverride(ModelOf(m).GetDeclaredSymbol(method)) || IsOwnToString(method) && !IsUnasked(method)) && !IsNumbered(ModelOf(m).GetDeclaredSymbol(method))
                || m is OperatorDeclarationSyntax op && !IsOwnForm(op) || (m is PropertyDeclarationSyntax p && ModelOf(m).GetDeclaredSymbol(p) is IPropertySymbol own && !own.IsStatic && !IsAutoProperty(own) && !IsNumbered(own))).ToList();
            // What is written here once it's asked for: its own `ToString`, by text (Lowerer.Text.Own.cs), and what a struct in
            // parts does
            var later = new List<ISymbol>();
            if (parts.SelectMany(part => part.Members).OfType<MethodDeclarationSyntax>().Any(IsUnasked) && OwnToString(symbol) is IMethodSymbol says)
                later.Add(says);
            if (onDemand)
                foreach (var member in members.ToList())
                {
                    var its = ModelOf(member.SyntaxTree).GetDeclaredSymbol(member);
                    if (its is IMethodSymbol method && (IsAskedByName(method, kind) || IsObjectOverride(method)) || IsOnDemand(its) && queued.Contains(its))
                        continue;
                    members.Remove(member);
                    if (IsOnDemand(its))
                        later.Add(its);
                }
            if (fields.Count == 0 && autoProperties.Count == 0 && members.Count == 0 && later.Count == 0 && !ScreenFieldsIn(symbol, kind) && !(data && IsNulled(symbol)))
            {
                Line(0, header + " { }");
                model = outer;
                return;
            }
            Line(0, header.ToString());
            Line(0, "{");
            if (data && NoneField(symbol) is string tag)
                Line(1, tag);
            // A class's fields are its state whatever their access, as a MonoBehaviour's are
            foreach (var field in fields)
            {
                model = ModelOf(field.DeclaringSyntaxReferences[0].SyntaxTree);
                Field(field, kind, anyAccess: data);
            }
            foreach (var property in autoProperties)
            {
                model = ModelOf(property.DeclaringSyntaxReferences[0].SyntaxTree);
                Field(property, kind, anyAccess: data);
            }
            // The game's input carries what its code asks of the player's camera and screen (Identity.Screen)
            ScreenFieldsOf(symbol, kind, members.OfType<MethodDeclarationSyntax>().Any(m => m.Identifier.ValueText == "Sample"));
            foreach (var member in members)
            {
                model = ModelOf(member.SyntaxTree);
                output.Append('\n');
                Member(member, symbol, kind);
            }
            model = outer;
            foreach (var member in later)
                rooms[member] = (output, output.Length);
            Line(0, "}");
        }

        void Member(MemberDeclarationSyntax syntax, INamedTypeSymbol owner, string kind)
        {
            switch (syntax)
            {
                case MethodDeclarationSyntax method:
                    Method(method, owner, kind);
                    break;
                case OperatorDeclarationSyntax does:
                    Operator(does);
                    break;
                case PropertyDeclarationSyntax property:
                    Property(property);
                    break;
            }
        }

        // Where a type written before anything asked for one of its members has room for it
        readonly Dictionary<ISymbol, (StringBuilder In, int At)> rooms = new Dictionary<ISymbol, (StringBuilder, int)>(SymbolEqualityComparer.Default);

        // One that's asked for, put at the end of its type. A type that isn't written yet is written with it
        void Late(MemberDeclarationSyntax syntax, ISymbol member)
        {
            var type = member.ContainingType;
            if (!rooms.TryGetValue(member, out var room))
            {
                Reach(type);
                return;
            }
            rooms.Remove(member);
            Into(SpaceOf(type), type);
            From(syntax);
            int from = output.Length;
            if (output[room.At - 2] != '{')
                output.Append('\n');
            Member(syntax, type, Kind(type));
            MoveUp(from, room.At);
        }

        static bool IsObjectOverride(IMethodSymbol method)
        {
            for (var m = method?.OverriddenMethod; m != null; m = m.OverriddenMethod)
                if (m.ContainingType.SpecialType == SpecialType.System_Object || m.ContainingType.SpecialType == SpecialType.System_ValueType)
                    return true;
            return false;
        }

        static bool IsAutoProperty(IPropertySymbol property) =>
            property != null && !property.IsStatic && property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property));

        // Writes a field, and gives its default as written (null where it has none). An identity's fields are the
        // component's whatever their access: a MonoBehaviour's private fields are its state too.
        string Field(ISymbol member, string kind, bool anyAccess = false)
        {
            var type = member is IFieldSymbol f ? f.Type : ((IPropertySymbol)member).Type;
            var syntax = member.DeclaringSyntaxReferences[0].GetSyntax();
            var at = syntax is VariableDeclaratorSyntax v ? v.Identifier : ((PropertyDeclarationSyntax)syntax).Identifier;
            if (member.DeclaredAccessibility != Accessibility.Public && !anyAccess)
                Report(at, "PCS0004", $"`{member.Name}` must be `public`.");

            var text = new StringBuilder("    ");
            text.Append(PassedAttributes(member, kind));
            if (!Has(member, ResultMark) && IsMatchResult(member)) // (`[field: MatchResult]`)
                text.Append('[').Append(ResultMark).Append("] ");
            text.Append(SceneMark(type));
            if (IsLocalMember(member))
                text.Append("local ");
            var length = Attribute(member, "Length");
            // A field's type: what Unity saves of a vector of bools is no Purr value (Lowerer.Unity.Masks.cs)
            namingField = true;
            try
            {
                return FieldOf(member, type, syntax, at, text, length);
            }
            finally
            {
                namingField = false;
            }
        }

        // The type a field is written with where it says more than the C# one: a static's reference (Identity.Statics)
        string fieldTypeSaid;

        string FieldOf(ISymbol member, ITypeSymbol type, SyntaxNode syntax, SyntaxToken at, StringBuilder text, AttributeData length)
        {
            Named(at, member.Name, "a field", declares: false);
            // An array with its length said is the simulation's fixed array; with none it is a list (Lowerer.Arrays.cs)
            if (type is IArrayTypeSymbol array && length != null)
            {
                if (!(length.ConstructorArguments[0].Value is int n) || n < 1 || array.Rank != 1)
                {
                    Report(at, "PCS0021", $"[Length] on `{member.Name}` needs a one-dimensional array and a length of at least 1: `[Length(8)] public {Describe(array.ElementType)}[] {member.Name};`");
                    return null;
                }
                text.Append(TypeOf(member, array.ElementType, syntax)).Append('[').Append(n.ToString(CultureInfo.InvariantCulture)).Append(']');
            }
            else
            {
                text.Append(fieldTypeSaid ?? TagFieldType(member) ?? TypeOf(member, type, syntax)); // (a field read as a tag: Identity.TagSearch)
            }
            text.Append(' ').Append(Word(member.Name));

            var def = Attribute(member, "Default");
            var initializer = (syntax as VariableDeclaratorSyntax)?.Initializer?.Value ?? (syntax as PropertyDeclarationSyntax)?.Initializer?.Value;
            string value = null;
            if (def != null && initializer != null)
                Report(at, "PCS0022", $"`{member.Name}` has two defaults. Keep either [Default] or the `=` value.");
            else if (def != null)
                value = DefaultValue(member, type, def, syntax);
            else if (initializer != null)
            {
                value = TagFieldDefault(member, initializer) ?? (StartsInConstructor(member.ContainingType) ? null : WorkedOut(member, initializer)) ?? DefaultExpression(initializer);
                if (StartsInConstructor(member.ContainingType)) // (said where one is made: Lowerer.Small.cs)
                    value = null;
            }
            if (value is null or "default" && MadeByUnity(member, type))
                value = TypeName(type, syntax) + " { }";
            if (value != null)
                text.Append(" = ").Append(value);
            From(syntax);
            Line(0, text.Append(';').ToString());
            return value;
        }

        string DefaultValue(ISymbol member, ITypeSymbol fieldType, AttributeData attribute, SyntaxNode at)
        {
            var args = attribute.ConstructorArguments;
            // Text, an enum's member and a list's elements: [Default("Player")], [Default(Phase.Playing)], [Default(new[] { 0, 1 })]
            if (args.Length == 1 && fieldType.SpecialType == SpecialType.System_String)
            {
                if (args[0].Value is string text)
                    return Quote(text);
                Report(at, "PCS0007", $"`{member.Name}` is text, so its default must be too: [Default(\"...\")].");
                return "\"\"";
            }
            if (args.Length == 1 && fieldType.TypeKind == TypeKind.Enum)
            {
                if (args[0].Kind == TypedConstantKind.Enum && Same(args[0].Type, fieldType))
                    return Constant(args[0]);
                Report(at, "PCS0007", $"The default of `{member.Name}` must be a member of {fieldType.Name}: [Default({fieldType.Name}.{fieldType.GetMembers().OfType<IFieldSymbol>().FirstOrDefault()?.Name ?? "..."})].");
                return "default";
            }
            if (args.Length == 1 && IsCollection(fieldType, "List"))
            {
                if (args[0].Kind == TypedConstantKind.Array)
                    return "[" + string.Join(", ", args[0].Values.Select(Constant)) + "]";
                Report(at, "PCS0007", $"The default of `{member.Name}` must be a list: [Default(new[] {{ ... }})].");
                return "[]";
            }
            if ((IsPurr(fieldType, "Grid2") || IsPurr(fieldType, "Grid3")) && args.Length == 1 && args[0].Kind == TypedConstantKind.Array)
                return fieldType.Name + "(" + string.Join(", ", args[0].Values.Select(v => Convert.ToInt32(v.Value, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture))) + ")";
            var values = args.Length == 1 && args[0].Kind == TypedConstantKind.Array
                ? args[0].Values.Select(v => v.Value).ToList()
                : args.Select(v => v.Value).ToList();
            string type = TypeName(fieldType, at);
            int wanted = Components(type);
            if (values.Count != wanted && !(type == "Color" && values.Count == 3))
            {
                Report(at, "PCS0006", $"[Default] on `{member.Name}` needs {wanted} number{(wanted == 1 ? "" : "s")} for a {type}, not {values.Count}.");
                return "0";
            }
            if (wanted == 1)
            {
                var value = values[0];
                switch (fieldType.SpecialType)
                {
                    case SpecialType.System_Single when value is float || value is int:
                    case SpecialType.System_Double when value is float || value is int || value is double:
                        return fieldType.SpecialType == SpecialType.System_Single
                            ? Number(Convert.ToDouble(value, CultureInfo.InvariantCulture), true)
                            : Fractional(Number(Convert.ToDouble(value, CultureInfo.InvariantCulture), false)) + "d";
                    case SpecialType.System_Int32 when value is int i:
                        return WholeNumber(i);
                    case SpecialType.System_Boolean when value is bool b:
                        return b ? "true" : "false";
                }
                Report(at, "PCS0007", $"[Default({Show(value)})] doesn't match `{member.Name}`, which is a {type}. Use {Example(fieldType)}.");
                return "0";
            }
            if (values.Any(v => !(v is float || v is int)))
            {
                Report(at, "PCS0007", $"[Default(...)] on `{member.Name}` needs numbers, one for each part of a {type}.");
                return "0";
            }
            return type + "(" + string.Join(", ", values.Select(v => Number(Convert.ToDouble(v, CultureInfo.InvariantCulture), true))) + ")";
        }

        static int Components(string type) => type switch
        {
            "float2" or "int2" or "bool2" => 2,
            "float3" or "int3" or "bool3" => 3,
            "float4" or "int4" or "bool4" or "Color" or "quaternion" => 4,
            _ => 1,
        };

        static string Show(object value) => value is bool b ? (b ? "true" : "false") : value is float f ? Number(f, true) + "f" : Convert.ToString(value, CultureInfo.InvariantCulture);

        static string Example(ITypeSymbol type) => type.SpecialType switch
        {
            SpecialType.System_Single => "[Default(1f)]",
            SpecialType.System_Int32 => "[Default(1)]",
            SpecialType.System_Boolean => "[Default(true)]",
            _ => "[Default(...)]",
        };

        // A struct's method: an input's Sample, Sanitize and Extrapolate have no return type in Purr.
        void Method(MethodDeclarationSyntax syntax, INamedTypeSymbol owner, string kind)
        {
            var symbol = model.GetDeclaredSymbol(syntax);
            if (symbol.IsStatic)
            {
                // A static method of a struct is a function of its namespace.
                Reach(symbol);
                return;
            }
            Begin(syntax, "method");
            if (IsHalf(symbol))
                HalfRefused(symbol);
            if (IsAskedOfInput(symbol, kind))
            {
                Line(1, symbol.Name + "(" + ScreenSampled(owner, symbol, SampledDevices(symbol, Parameters(symbol.Parameters, syntax))) + ")");
                int body = output.Length;
                Body(syntax, 1);
                ScreenSampleCopies(owner, symbol, body);
                return;
            }
            string mut = WritesOwnFields(syntax, owner) ? "mut " : "";
            if (mut.Length > 0 && IsOwnToString(syntax))
                Report(syntax.Identifier, "PCS0157", $"`ToString` changes `{owner.Name}`, which it can't in simulated code. Change it in a method of its own, and let `ToString` read it.");
            Line(1, PassedAttributes(symbol) + (IsDev(symbol) && !IsDev(owner) ? "dev " : "") + mut + Signature(symbol, syntax));
            Body(syntax, 1);
            SampledCopy(symbol, () =>
            {
                Begin(syntax, "method");
                Line(1, mut + Signature(symbol, syntax));
                Body(syntax, 1);
            });
        }

        // `void Sample()` that reads the devices by the engine's own words (`Input.IsActionPressed("fire")`) and takes no
        // `Devices`: it runs on the player's machine, which hands it them
        string SampledDevices(IMethodSymbol method, string parameters) =>
            method.Name != "Sample" || code == null || !code.Devices || code.DevicesParameter != null ? parameters
            : (parameters.Length == 0 ? "" : parameters + ", ") + "Devices " + code.DevicesName;

        void Operator(OperatorDeclarationSyntax syntax)
        {
            var symbol = model.GetDeclaredSymbol(syntax);
            Begin(syntax, "method");
            Line(1, TypeName(symbol.ReturnType, syntax) + " operator " + syntax.OperatorToken.Text + "(" + Parameters(symbol.Parameters, syntax) + ")");
            Body(syntax, 1);
        }

        void Property(PropertyDeclarationSyntax syntax)
        {
            var symbol = model.GetDeclaredSymbol(syntax);
            AccessorDeclarationSyntax hidden = null;
            string setter = "Set" + symbol.Name;
            while (symbol.ContainingType.GetMembers(setter).Length > 0)
                setter += "Given";
            Line(1, TypeName(symbol.Type, syntax) + " " + Word(symbol.Name));
            Line(1, "{");
            if (syntax.ExpressionBody != null)
            {
                Begin(syntax, "method");
                Line(2, "get");
                Body(syntax.ExpressionBody, 2);
            }
            foreach (var accessor in syntax.AccessorList?.Accessors ?? default)
            {
                Begin(accessor, "method");
                if (accessor.IsKind(SyntaxKind.GetAccessorDeclaration) && symbol.ContainingType.TypeKind == TypeKind.Struct && WritesOwnFields(accessor, symbol.ContainingType))
                    Report(accessor, "PCS0157", $"Reading `{symbol.Name}` changes `{symbol.ContainingType.Name}`, which a `get` can't in simulated code. Make it a method: `public {symbol.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} Take{symbol.Name}()`.");
                Line(2, accessor.Keyword.Text);
                if (hidden == null && accessor.IsKind(SyntaxKind.SetAccessorDeclaration) && HidesField(accessor))
                {
                    hidden = accessor;
                    Line(2, "{");
                    Line(3, setter + "(value);");
                    Line(2, "}");
                }
                else
                    Body(accessor, 2);
            }
            Line(1, "}");
            if (hidden == null)
                return;
            output.Append('\n');
            // `this.value` in a `set`, whose own `value` hides the field: the code is a method that names what it is given apart
            Begin(hidden, "method");
            var handed = model.GetDeclaredSymbol(hidden).Parameters.Last();
            renamed[handed] = ChainName("given", hidden);
            Line(1, "mut void " + setter + "(" + TypeName(symbol.Type, syntax) + " " + renamed[handed] + ")");
            Body(hidden, 1);
        }

        // Whether a `set` reaches a field named `value`, which only `this.` does.
        bool HidesField(AccessorDeclarationSyntax accessor) =>
            accessor.Under<MemberAccessExpressionSyntax>().Any(m => m.Name.Identifier.ValueText == "value" && Strip(m.Expression) is ThisExpressionSyntax);

        bool WritesOwnFields(SyntaxNode syntax, INamedTypeSymbol owner)
        {
            owner = owner.OriginalDefinition;
            // (a body of a closed hierarchy's writes the value, of any class of it: Lowerer.Values.Hierarchy.cs)
            if (KeptFamily(owner) is Family family)
                return FamilyBodyWrites(family, syntax);
            // A method that calls itself, or one that calls it back, writes what the rest of it does
            if (!writesAsked.Add(syntax))
                return false;
            var outer = model;
            model = ModelOf(syntax.SyntaxTree); // (one it calls can be in another file)
            try
            {
                bool Own(ExpressionSyntax place) =>
                    model.GetSymbolInfo(Root(place)).Symbol is ISymbol s && (s is IFieldSymbol || s is IPropertySymbol) && Same(s.ContainingType, owner) && !s.IsStatic
                    || Root(place) is ThisExpressionSyntax;
                return Writes(syntax).Any(Own)
                    || syntax.Under<InvocationExpressionSyntax>().Any(call =>
                        model.GetSymbolInfo(call).Symbol is IMethodSymbol m
                        && (CalledWithin(call) is ExpressionSyntax on ? Own(on) && Changes(m, on) // `tiles.Add(tile)`
                            : Same(m.ContainingType, owner) && !m.IsStatic && call.Expression is IdentifierNameSyntax
                                && m.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax callee && WritesOwnFields(callee, owner)));
            }
            finally
            {
                writesAsked.Remove(syntax);
                model = outer;
            }
        }

        readonly HashSet<SyntaxNode> writesAsked = new HashSet<SyntaxNode>();

        // ---- Enums, constants, assets ----

        void Enum(EnumDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            Declare(symbol, syntax, syntax.Identifier);
            string backing = symbol.EnumUnderlyingType?.SpecialType switch
            {
                SpecialType.System_Byte => " : byte",
                SpecialType.System_UInt16 => " : ushort",
                SpecialType.System_Int32 => "",
                _ => null,
            };
            // Several members at once, by [Flags] or by what the game's code does with it (Lowerer.Flags.cs)
            bool flags = IsFlags(symbol);
            if (backing == null)
            {
                Report(syntax.Identifier, "PCS0023", StoredRefused(symbol, flags));
                backing = "";
            }
            if (flags)
                FlagsDeclared(syntax, symbol);
            Line(0, (flags ? "flags enum " : "enum ") + symbol.Name + backing);
            Line(0, "{");
            foreach (var member in syntax.Members)
            {
                // A flags enum's member is the number C# gives it, written or not: Purr numbers one with no value as
                // the next free bit. A plain enum's value worked out from other members (`Both = Left | Right`) is
                // written as its number: Purr's takes an int, which a member isn't
                string value = flags ? " = " + FlagsMember(member, symbol)
                    : member.EqualsValue == null ? "" : " = " + (member.EqualsValue.Value.DescendantNodesAndSelf().Any(n => n is IdentifierNameSyntax && model.GetSymbolInfo(n).Symbol is IFieldSymbol other && other.ContainingType?.TypeKind == TypeKind.Enum)
                    && model.GetDeclaredSymbol(member) is IFieldSymbol declared && declared.HasConstantValue
                    ? WholeNumber(declared.ConstantValue) : Expression(member.EqualsValue.Value));
                Named(member.Identifier, member.Identifier.ValueText, "an enum's member", declares: false);
                Line(1, Word(member.Identifier.ValueText) + value + ",");
            }
            Line(0, "}");
        }

        void Constant(VariableDeclaratorSyntax syntax, IFieldSymbol field)
        {
            if (Has(field, "Asset"))
            {
                Asset(syntax, field);
                return;
            }
            Declare(field, syntax, syntax.Identifier);
            if (!field.IsConst && !(field.IsStatic && field.IsReadOnly))
            {
                Report(syntax.Identifier, "PCS0020", $"`{field.Name}` is a mutable static field, which isn't supported in simulated code. Move it into an `ISingleton` struct, or make it `const`.");
                return;
            }
            if (syntax.Initializer == null)
            {
                Report(syntax.Identifier, "PCS0024", $"`{field.Name}` is read-only but has no value. Give it one where you declare it.");
                return;
            }
            // (A table no constant holds is the match's, in a class of any kind, where nothing changes it: Identity.Statics)
            if (IsPlainTable(field))
            {
                Report(syntax.Identifier, "PCS0020", $"`{field.Name}` changes, so it can't be a static of `{field.ContainingType.Name}` in simulated code. Declare it in a class that derives from SimulatedIdentity, where the match keeps it.");
                return;
            }
            Begin(syntax, "constant");
            Line(0, "const " + TypeName(field.Type, syntax) + " " + PurrName(field) + " = " + (WorkedOut(field, syntax.Initializer.Value) ?? DefaultExpression(syntax.Initializer.Value)) + ";");
        }

        void Asset(VariableDeclaratorSyntax syntax, IFieldSymbol field)
        {
            Declare(field, syntax, syntax.Identifier);
            if (!field.IsStatic || !field.IsReadOnly)
                Report(syntax.Identifier, "PCS0025", $"An [Asset] field must be `static readonly`: `[Asset(\"...\")] public static readonly {field.Type.Name} {field.Name};`");
            var path = Attribute(field, "Asset").ConstructorArguments[0].Value as string;
            Line(0, PassedAttributes(field) + "asset " + TypeName(field.Type, syntax) + " " + PurrName(field) + " = " + Quote(path) + ";");
        }

        // ---- Attributes Purr has too: written as they are ----

        string PassedAttributes(ISymbol symbol, string fieldKind = null)
        {
            var list = new List<string>();
            foreach (var a in WithOrder(symbol))
            {
                if (a.AttributeClass == null || !IsApiSpace(a.AttributeClass.ContainingNamespace) || Spelling.Contains(a.AttributeClass.Name))
                    continue;
                // A view's [After]/[Before] of other views: the native ones it names, by their Purr names; a plain one
                // is the passes' to order (Identity.Passes)
                if (symbol is IMethodSymbol view && ViewOrder(view, a) is string ordered)
                {
                    if (ordered.Length > 0)
                        list.Add(ordered);
                    continue;
                }
                // Generic `[Before<Player>]`/`[After<Player>]` and `[Before(Stages.Tick)]`/`[After(Stages.Physics)]` are resolved in TickOrder
                if ((a.AttributeClass.Name == "BeforeAttribute" || a.AttributeClass.Name == "AfterAttribute")
                    && (a.AttributeClass.Arity > 0 || a.ConstructorArguments.Length == 1 && IsPurr(a.ConstructorArguments[0].Type, "Stages")))
                    continue;
                string name = a.AttributeClass.Name.EndsWith("Attribute", StringComparison.Ordinal) ? a.AttributeClass.Name.Substring(0, a.AttributeClass.Name.Length - 9) : a.AttributeClass.Name;
                if (fieldKind != null && fieldKind is not ("input" or "struct") && name is "Min" or "Max" or "Clamp")
                {
                    Report(a.ApplicationSyntaxReference?.GetSyntax().GetLocation() ?? symbol.Locations[0], "PCS0069",
                        $"[{name}] can't limit the {fieldKind} field `{symbol.ContainingType.Name}.{symbol.Name}`. Remove it and limit the value when assigning it, or put [{name}] on an IInput field, a [Command] parameter or a plain value struct field.");
                    continue;
                }
                var args = a.ConstructorArguments.Select((v, i) => AttributeArgument(name, i, v, a, symbol)).Where(s => s != null).ToList();
                if (args.Count == 0 && name is "Before" or "After")
                    continue; // A method no entity runs (abstract, with no override): there's nothing to be on a side of
                list.Add(args.Count == 0 ? name : name + "(" + string.Join(", ", args) + ")");
            }
            // A native view that comes after a plain one: the native pass Unity's runner asks for (Identity.Passes)
            if (symbol is IMethodSymbol native && IsOrderedView(native) && IsNativeView(native) && NativePass(native) > 0)
                list.Add("Embed(" + NativePass(native) + ")");
            return list.Count == 0 ? "" : "[" + string.Join(", ", list) + "] ";
        }

        // [Before(nameof(Move))] names a declaration, so its text is a name, not text; an offset of 0 says nothing.
        string AttributeArgument(string attribute, int index, TypedConstant value, AttributeData data = null, ISymbol on = null)
        {
            if ((attribute == "Before" || attribute == "After") && value.Value is string declaration)
            {
                // nameof(Ball.Move) names a class's method, which is `Ball_Move` in Purr, in its own namespace, and with it
                // what runs in its place for the classes under it
                string name(IMethodSymbol m) => on == null ? PurrName(m) : RunsOf(m, on) is { Count: > 0 } runs ? string.Join(", ", runs) : null;
                var written = (data?.ApplicationSyntaxReference?.GetSyntax() as AttributeSyntax)?.ArgumentList?.Arguments.ElementAtOrDefault(index)?.Expression;
                if (written is InvocationExpressionSyntax nameof && nameof.ArgumentList.Arguments.Count == 1)
                {
                    var named = ModelOf(written).GetSymbolInfo(nameof.ArgumentList.Arguments[0].Expression);
                    var method = (named.Symbol ?? named.CandidateSymbols.FirstOrDefault()) as IMethodSymbol;
                    if (method != null && BesideItsClass(method))
                        return name(method);
                }
                // "Move" is the class's own method where it or a class above it has one, as `nameof(Move)` is; any other
                // text is Purr's name
                for (var of = on?.ContainingType; of != null; of = of.BaseType)
                    if (of.GetMembers(declaration).OfType<IMethodSymbol>().FirstOrDefault(BesideItsClass) is IMethodSymbol own)
                        return name(own);
                return declaration;
            }
            if (attribute == "Stage" && index == 1 && value.Value is int offset && offset == 0)
                return null;
            return Constant(value);
        }

        string Constant(TypedConstant value)
        {
            switch (value.Kind)
            {
                case TypedConstantKind.Enum:
                    var type = (INamedTypeSymbol)value.Type;
                    var member = type.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => f.HasConstantValue && Equals(f.ConstantValue, value.Value));
                    Reach(type);
                    return member != null ? Reference(type) + "." + member.Name : Reference(type) + "(" + value.Value + ")";
                case TypedConstantKind.Type:
                    return TypeName((ITypeSymbol)value.Value, null);
                case TypedConstantKind.Array:
                    return "[" + string.Join(", ", value.Values.Select(Constant)) + "]";
            }
            return value.Value switch
            {
                string s => Quote(s),
                bool b => b ? "true" : "false",
                float f => Number(f, true),
                double d => Number(d, false),
                null => "default",
                _ => WholeNumber(value.Value),
            };
        }

        static string Quote(string s) => "\"" + (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("\n", "\\n").Replace("\r", "\\r").Replace("\t", "\\t") + "\"";
    }
}
