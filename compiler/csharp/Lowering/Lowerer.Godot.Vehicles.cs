// Cars in a Godot .NET game's simulated C#: a SimulatedVehicleBody3D, and the VehicleWheel3D nodes under one, driven,
// steered, braked and read by Godot's own names. GDScript's do the same
// (godot/addons/purr/build/purr_lower_vehicle.gd): a car's body has a Vehicles.Vehicle, which its own code has as
// `vehicle`, and each wheel is an entity of its own with a Vehicles.VehicleWheel (packages/vehicles).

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
        // What a car is told to do, all its wheels or one: the component's field, and its functions' name in the package
        static readonly Dictionary<string, (string Field, string Does)> GodotSaid = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
        {
            ["EngineForce"] = ("engineForce", "EngineForce"), ["Steering"] = ("steering", "Steering"), ["Brake"] = ("brake", "Brake"),
        };

        // Whether the car's engine force and steering are a wheel's, likewise
        static readonly Dictionary<string, (string Field, string Does)> GodotTakes = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
        {
            ["UseAsTraction"] = ("drives", "Drives"), ["UseAsSteering"] = ("steers", "Steers"),
        };

        // A wheel's settings, as Vehicles.VehicleWheel has them
        static readonly Dictionary<string, string> GodotWheelSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["WheelRadius"] = "radius", ["WheelRestLength"] = "restLength", ["WheelFrictionSlip"] = "frictionSlip", ["WheelRollInfluence"] = "rollInfluence",
            ["SuspensionTravel"] = "travel", ["SuspensionStiffness"] = "stiffness", ["SuspensionMaxForce"] = "mostForce",
            ["DampingCompression"] = "compression", ["DampingRelaxation"] = "relaxation",
        };

        // What a wheel says of the last step: {0} its Box3D.Wheel
        static readonly Dictionary<string, string> GodotWheelStates = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["IsInContact"] = "{0}.grounded", ["GetSkidinfo"] = "Vehicles.GripOf({0})", ["GetRpm"] = "Vehicles.RpmOf({0})",
            ["GetContactPoint"] = "{0}.point", ["GetContactNormal"] = "{0}.normal",
        };

        static bool IsGodotWheel(ITypeSymbol type) => type?.Name == "VehicleWheel3D" && IsGodot(type);

        // The addon's own class that drives a car by its pedals (godot/addons/purr/csharp/PurrCar.cs), lowered as the
        // game's are; the scene's build writes the systems that read it (PurrLowerVehicle.driven)
        bool IsPurrCar(INamedTypeSymbol type) => IsGodotHost && type.Name == "PurrCar" && NamespaceEquals(type.ContainingNamespace, "PurrNet.Cheetah");

        // A node class that is a car's, or Godot's own VehicleBody3D
        static bool IsGodotCar(ITypeSymbol type)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == "SimulatedVehicleBody3D" && NamespaceEquals(t.ContainingNamespace, "PurrNet.Cheetah") || t.Name == "VehicleBody3D" && IsGodot(t))
                    return true;
            return false;
        }

        // Whether the code runs for a car: in its class, or a static entry with a car among its parameters
        static bool GodotOwnCar(Facts f) =>
            f.Identity != null ? IsGodotCar(f.Identity) : f.Entry && f.Components.Any(b => b.Parameter != null && IsGodotCar(b.Type));

        // The facts of a car's or a wheel's member. False for any other
        bool GodotLearnVehicle(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver, bool self)
        {
            string of = symbol.ContainingType.Name;
            var use = IsWritten(node) ? Access.Write : Access.Read;
            if (of == "VehicleBody3D" && GodotSaid.ContainsKey(symbol.Name))
            {
                if (self && GodotReceiverType(f, receiver) != null)
                {
                    f.GodotVehicle = Max(f.GodotVehicle, use);
                    return true;
                }
            }
            else if (of != "VehicleWheel3D" && !(receiver != null && IsGodotWheel(f.Model.GetTypeInfo(receiver).Type)))
            {
                return false;
            }
            else if (GodotSaid.ContainsKey(symbol.Name) || use == Access.Write && GodotTakes.ContainsKey(symbol.Name))
            {
                GodotLearnItsCar(f);
            }
            f.World = Max(f.World, use);
            return true;
        }

        // A wheel told by its own car's code is told with what that code has said of the car so far, which the World
        // doesn't have yet
        void GodotLearnItsCar(Facts f)
        {
            if (!GodotOwnCar(f))
                return;
            f.GodotVehicle = Max(f.GodotVehicle, Access.Read);
            f.Entity = true;
        }

        // The car of a wheel as the arguments that follow the wheel in packages/vehicles (CarOf): nothing for code that
        // runs for no car
        string GodotItsCar(SyntaxNode at) =>
            code.GodotVehicle != Access.None && GodotOwnCar(code) ? ", " + OwnEntity(at) + ", " + VehicleHere : "";

        // A wheel's member read. Null for one any node has (`Entity`)
        string GodotWheelMember(ExpressionSyntax m, string name, string wheel)
        {
            if (IsWritten(m))
                return GodotVehicleWritten(m, name);
            string world = TheWorld(m);
            if (GodotSaid.TryGetValue(name, out var said))
                return "Vehicles." + said.Does + "Of(" + world + ", " + wheel + GodotItsCar(m) + ")";
            if (GodotTakes.TryGetValue(name, out var takes) || GodotWheelSettings.ContainsKey(name))
                return world + ".Get<Vehicles.VehicleWheel>(" + wheel + ")." + (takes.Field ?? GodotWheelSettings[name]);
            string of = name is "Position" or "Quaternion" or "Rotation" ? "PoseOnCar" : "PoseOf";
            switch (name)
            {
                case "Position":
                case "GlobalPosition":
                    return Use("GodotWheel" + name,
                        "// A VehicleWheel3D's " + name + ": where its suspension has it, " + (name == "Position" ? "on its car" : "in the world") + "\n" +
                        "float3 GodotWheel" + name + "(World world, Entity wheel)\n" +
                        "{\n" +
                        "    if (Vehicles." + of + "(world, wheel, out var at, out _)) return at;\n" +
                        "    return default;\n" +
                        "}\n") + "(" + world + ", " + wheel + ")";
                case "Quaternion":
                case "Rotation":
                case "GlobalRotation":
                {
                    string turn = of == "PoseOnCar" ? "GodotWheelTurn" : "GodotWheelGlobalTurn";
                    string turned = Use(turn,
                        "// A VehicleWheel3D's turn, steered and rolled, " + (of == "PoseOnCar" ? "on its car" : "in the world") + "\n" +
                        "quaternion " + turn + "(World world, Entity wheel)\n" +
                        "{\n" +
                        "    if (Vehicles." + of + "(world, wheel, out _, out var turned)) return turned;\n" +
                        "    return quaternion.identity;\n" +
                        "}\n") + "(" + world + ", " + wheel + ")";
                    return name == "Quaternion" ? turned : GodotAngles("Rotation", turned, false, false, null);
                }
            }
            return RefuseAt(m, "PGC0011", $"`{name}` of a VehicleWheel3D isn't part of the match. Simulated code has its `EngineForce`, `Steering`, `Brake`, settings (`WheelRadius`, `SuspensionStiffness`, ...), place and contact: `IsInContact()`, `GetSkidinfo()`, `GetRpm()`. Change what only shows on screen in a [View] method.");
        }

        // What a car or a wheel can't be set by: anything but an assignment of its own (`Brake++`, `ref`), a wheel's place
        string GodotVehicleWritten(ExpressionSyntax m, string name)
        {
            if (GodotSaid.ContainsKey(name) || GodotWheelSettings.ContainsKey(name))
                return RefuseAt(m, "PGC0011", $"Set `{m}` in a statement of its own: `{m} = ...;` or `{m} += ...;`.");
            if (GodotTakes.ContainsKey(name))
                return RefuseAt(m, "PGC0011", $"Set `{m}` in a statement of its own: `{m} = ...;`.");
            return name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "RotationDegrees" or "GlobalRotation" or "GlobalRotationDegrees"
                    or "Basis" or "GlobalBasis" or "Transform" or "GlobalTransform" or "Scale"
                ? GodotWheelPlaced(m, name)
                : RefuseAt(m, "PGC0011", $"`{name}` of a VehicleWheel3D isn't part of the match. Change what only shows on screen in a [View] method.");
        }

        string GodotWheelPlaced(SyntaxNode at, string name) =>
            RefuseAt(at, "PGC0011", $"A wheel's `{name}` is where its scene hangs it and what its suspension does, so simulated code only reads it. Move the VehicleWheel3D in the scene, or set its `WheelRestLength`, `SuspensionTravel` or `Steering`.");

        // `EngineForce = v;`, `FrontLeft.Brake += v;`, `FrontLeft.WheelRadius = v;`. Null for any other assignment
        string GodotVehicleAssignment(AssignmentExpressionSyntax a)
        {
            var left = Strip(a.Left);
            if (!IsGodotHost || code == null || !(model.GetSymbolInfo(left).Symbol is IPropertySymbol p) || !IsGodot(p.ContainingType) || p.IsStatic)
                return null;
            string name = p.Name;
            var receiver = left is MemberAccessExpressionSyntax m ? m.Expression : null;
            bool wheel = p.ContainingType.Name == "VehicleWheel3D" || receiver != null && IsGodotWheel(model.GetTypeInfo(receiver).Type);
            bool said = GodotSaid.TryGetValue(name, out var does), takes = !said && GodotTakes.TryGetValue(name, out does);
            if (!wheel && !(said && p.ContainingType.Name == "VehicleBody3D"))
                return null;
            string op = CompoundOperator(a);
            if (!said && !takes && !GodotWheelSettings.ContainsKey(name) || !IsStatementOfItsOwn(a)
                || !a.IsKind(SyntaxKind.SimpleAssignmentExpression) && (op == null || takes))
                return GodotVehicleWritten(left, name);
            string value = Expression(a.Right);
            if (!wheel && SelfEntity(receiver, code) && code.GodotVehicle == Access.Write)
                return "Vehicles.Set" + does.Does + "(" + VehicleHere + ", " + (op == null ? value : VehicleHere + "." + does.Field + " " + op + " (" + value + ")") + ")";
            if (ParallelEditRefused(a, wheel ? "Vehicles.VehicleWheel" : "Vehicles.Vehicle"))
                return "";
            string own = wheel && (said || takes) ? GodotItsCar(a) : "";
            return GodotVehicleSet(wheel, name, op, own != "") + "(" + TheWorld(a) + ", " + EntityText(receiver) + own + ", " + value + ")";
        }

        // The function that sets a member of another entity's car or of a wheel: its arguments are worked out before the
        // entity is edited, and the entity once
        string GodotVehicleSet(bool wheel, string name, string op, bool own)
        {
            string does = GodotSaid.TryGetValue(name, out var said) ? said.Does : GodotTakes.TryGetValue(name, out var takes) ? takes.Does : null;
            string how = op == null ? "" : op switch { "+" => "Add", "-" => "Subtract", "*" => "Multiply", _ => "Divide" };
            string called = (wheel ? "GodotWheel" : "GodotCar") + name + how + (own ? "ByCar" : "");
            string of = wheel ? "wheel" : "car", from = own ? ", car, held" : "";
            string To(string was) => op == null ? "value" : was + " " + op + " value";
            string text = "// Godot's " + name + " of a " + (wheel ? "VehicleWheel3D" : "VehicleBody3D") + (own ? ", set by its car's code: `held` is what that has said of the car so far" : "") + "\n" +
                "void " + called + "(mut World world, Entity " + of + (own ? ", Entity car, Vehicles.Vehicle held" : "") + ", " + (does != null && said.Does == null ? "bool" : "float") + " value)\n{\n";
            if (!wheel)
                text += "    world.Edit<Vehicles.Vehicle>(car, edited) { Vehicles.Set" + does + "(edited, " + To("edited." + said.Field) + "); }\n";
            else if (does == null)
                text += "    world.Edit<Vehicles.VehicleWheel>(wheel, edited) { edited." + GodotWheelSettings[name] + " " + op + "= value; }\n";
            else
                text += "    var of = Vehicles.CarOf(world, wheel" + from + ");\n" +
                    (op == null ? "" : "    float to = " + To("Vehicles." + does + "Of(world, wheel" + from + ")") + ";\n") +
                    "    world.Edit<Vehicles.VehicleWheel>(wheel, edited) { Vehicles.Set" + does + "(edited, of, " + (op == null ? "value" : "to") + "); }\n";
            return Use(called, text + "}\n");
        }

        // A wheel's method. Null for what any node has (`QueueFree`)
        string GodotWheelCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            string name = method.Name;
            if (GodotWheelStates.TryGetValue(name, out var state))
                return string.Format(state, TheWorld(call) + ".Get<Box3D.Wheel>(" + EntityText(receiver) + ")");
            switch (name)
            {
                case "GetContactBody":
                    return "Vehicles.GroundOf(" + TheWorld(call) + ", " + EntityText(receiver) + ")";
                case "GetParent":
                {
                    string car = TheWorld(call) + ".Get<Box3D.Part>(" + EntityText(receiver) + ").of";
                    var typed = method.IsGenericMethod ? method.TypeArguments[0] : null;
                    return typed != null && IsIdentity(typed) ? "Entity<" + ComponentName(typed) + ">(" + car + ")" : car;
                }
                case "QueueFree":
                case "GetChildCount":
                case "GetChild":
                    return null;
                case "Reparent":
                    return GodotWheelPlaced(call, "parent");
            }
            if (name.StartsWith("Rotate", StringComparison.Ordinal) || name is "Translate" or "TranslateObjectLocal" or "GlobalTranslate" or "LookAt")
                return GodotWheelPlaced(call, name.Contains("Translate") ? "Position" : "Rotation");
            return RefuseAt(call, "PGC0011", $"`{name}()` of a VehicleWheel3D isn't part of the match. Simulated code can ask it `IsInContact()`, `GetSkidinfo()`, `GetRpm()`, `GetContactBody()`, `GetContactPoint()` and `GetContactNormal()`.");
        }

        // Whether plain C# reads the car of a simulated class, or a wheel its field holds, which Godot's node doesn't have
        static bool GodotVehicleRead(string name, ExpressionSyntax receiver, ITypeSymbol of, CachedModel m)
        {
            if (!IsGodotWheel(of))
                return GodotSaid.ContainsKey(name) && IsIdentity(of) && IsGodotCar(of);
            if (!GodotSaid.ContainsKey(name) && !GodotWheelStates.ContainsKey(name) && name != "GetContactBody")
                return false;
            receiver = Strip(receiver);
            if (receiver is ElementAccessExpressionSyntax element)
                receiver = Strip(element.Expression);
            var held = m.GetSymbolInfo(receiver).Symbol;
            return held is IFieldSymbol or IPropertySymbol && !held.IsStatic && IsIdentity(held.ContainingType);
        }
    }
}
