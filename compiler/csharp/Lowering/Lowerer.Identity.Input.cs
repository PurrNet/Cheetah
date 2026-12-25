// A player's devices in the simulation's code.
//
// What a Unity script reads through `Input` (the Input Manager: `Input.GetKey(KeyCode.Space)`, `Input.GetAxisRaw(
// "Horizontal")`, `Input.GetButtonDown("Jump")`) and through the Input System's devices (`Keyboard.current.spaceKey
// .wasPressedThisFrame`) is a read of the simulation's `Devices`, which the method is handed with no parameter
// written, as it is the clock: `devices.keyboard.space.pressed`. A method the simulation runs for an entity reads
// the devices of the player who owns the entity (the host's for an entity nobody owns), and the game's input sends
// what the code reads of them and nothing else: a key the code names is a bit, a stick or the mouse's movement nine
// bytes at most. So a read is written by the name of what it reads, and a key the code can't name is refused.
//
// The Input Manager's names are read by the project's own bindings (ProjectSettings/InputManager.asset; Unity's
// defaults with none: Identity.Axes). A place on the screen (the mouse's, a touch's) is this machine's: what the
// simulation's code asks of it, through the camera or not, is made a field of the player's input (Identity.Screen),
// and a [View] method reads it as it is.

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
        // ---- What reads the devices ----

        // The Input System's devices, and what its controls are (`ReadValue` is `InputControl<T>`'s). Its actions
        // (`InputAction`, `PlayerInput`) are an asset of the project's, Unity's own objects as any other.
        static readonly HashSet<string> InputDevices = new HashSet<string>(StringComparer.Ordinal)
        {
            "InputDevice", "InputControl", "Keyboard", "Mouse", "Gamepad", "Pointer", "Touchscreen", "Joystick", "Pen",
        };

        static bool InInputSystem(ITypeSymbol type)
        {
            var ns = type?.ContainingNamespace;
            if (ns == null || ns.IsGlobalNamespace) return false;
            // ...and a touch screen's fingers (`Touchscreen.current.touches`, a ReadOnlyArray of them)
            return NamespaceEquals(ns, "UnityEngine.InputSystem.Controls")
                || NamespaceEquals(ns, "UnityEngine.InputSystem") && InputDevices.Contains(type.Name)
                || NamespaceEquals(ns, "UnityEngine.InputSystem.Utilities") && type.Name == "ReadOnlyArray";
        }

        static bool IsUnityInput(INamedTypeSymbol type) => IsUnity(type) && type.Name == "Input";

        // Whether a member is one the devices are read through: Unity's `Input`, Godot's `Input`, a finger `Input` gives (Identity.Touch),
        // or a device or a control of the Input System's.
        static bool ReadsDevices(ISymbol member) => member?.ContainingType is INamedTypeSymbol owner && (IsUnityInput(owner) || IsGodotInput(owner) || InInputSystem(owner) || IsUnityTouch(owner));

        // What PCS0550 says of a chain's lambda or a query's clause that reads the devices, which ChainQuiet takes for a
        // call that changes something: where it is read instead. Null where nothing of it reads them.
        string DevicesInChain(SyntaxNode body, string what)
        {
            var m = ModelOf(body);
            var read = body.DescendantNodesAndSelf().OfType<ExpressionSyntax>().FirstOrDefault(e =>
                (e is InvocationExpressionSyntax || e is MemberAccessExpressionSyntax && !(e.Parent is InvocationExpressionSyntax)) && ReadsDevices(m.GetSymbolInfo(e).Symbol));            return read == null ? null
                : $"{what} can't read player input (`{read}`). Read it on the line before, `var held = {read};`, and use `held`.";
        }

        // An expression that is a device or a control of the Input System's, or part of what the code asks of the
        // player's camera and screen (Identity.Screen), which the lowering reads its own way: no object of Unity's a
        // shown line is made for (Identity.Shown).
        bool IsDeviceRead(ExpressionSyntax e, CachedModel m) =>
            ReadsDevices(m.GetSymbolInfo(e).Symbol) || InInputSystem(m.GetTypeInfo(e).Type) || ScreenAny() && InScreen(e, m, out _);

        // The study (Identity.Facts): the code reads the devices here, or asks the screen (Identity.Screen).
        void LearnDevices(Facts f, SyntaxNode at, ISymbol member)
        {
            if (LearnScreen(f, at, member) || !ReadsDevices(member))
                return;
            f.ReadsDevices = true;
            f.DevicesAt = f.DevicesAt ?? at;
        }

        // Why code can't be handed the devices, in words that go after "which"; null where it can. The devices are
        // a tick's, of the player the tick's entity is owned by: what goes on over many ticks has none, what one
        // player asked for is no tick of the entity's player, and what runs once for the match is no player's.
        static string NoDevices(Facts f)
        {
            var method = f.Method;
            if (IsEnumerator(method.ReturnType))
                return "is a coroutine. Read input in a [Simulate] method and store what you need in a field.";
            if (method.IsAsync)
                return "is `async`. Read input in a [Simulate] method and store what you need in a field.";
            if (!f.Entry)
                return null;
            if (Has(method, "Command"))
                return "is a [Command]. Read the key where you call it: `if (Input.GetKeyDown(KeyCode.E)) " + method.Name + "();`";
            if (Has(method, "On") && Has(method, "Local"))
                return "is a [Local] method. Read input in a [View] or [Simulate] method.";
            if (f.Heard || f.Each)
                return "runs once for the match, not for a player's object. Read input in a [Simulate] method.";
            return null;
        }

        // A call made for another entity than the code's own (`target.Steer()`): the devices the caller is handed
        // are its own entity's owner's, which the other entity's method would read as its own.
        bool ForAnother(CallSite site, Facts f)
        {
            var through = site.Through == null ? null : HeldOf(site.Through, f);
            return through != null && through.Kind != Hold.Own;
        }

        // The devices as the code being written is handed them, by their name; null, with the refusal said, where
        // it is handed none.
        string DevicesHere(SyntaxNode at, string what)
        {
            if (code == null)
            {
                // A local function is a method's, and handed none (as a lambda that isn't written into its lines)
                if (at.FirstAncestorOrSelf<LocalFunctionStatementSyntax>() != null && at.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax outer)
                {
                    RefuseAt(at, "PCS0510", $"`{what}` can't be read in a lambda or a local function. Read it in `{outer.Identifier.ValueText}`'s own lines and keep the value in a local.");
                    return null;
                }
                RefuseAt(at, "PCS0521", $"`{what}` can only be read in a method, not in a property, an operator or a constant.");
                return null;
            }
            if (NoDevices(code) is string why)
            {
                RefuseAt(at, "PCS0510", $"`{what}` can't be read here, because `{code.Method.Name}` {why}");
                return null;
            }
            if (!code.Devices)
            {
                RefuseAt(at, "PCS0510", $"`{what}` can't be read in a lambda or a local function. Read it in `{code.Method.Name}`'s own lines and keep the value in a local.");
                return null;
            }
            return code.DevicesName;
        }

        // A call of a method that reads the devices, by code that is handed none: said at the call.
        string DevicesPassed(Facts callee, SyntaxNode at)
        {
            if (code.Devices)
                return code.DevicesName;
            string why = NoDevices(code);
            RefuseAt(at, "PCS0510", why != null
                ? $"`{callee.Method.Name}` reads player input and can't be called here, because `{code.Method.Name}` {why}"
                : $"`{callee.Method.Name}` reads player input, which isn't available here. Read it in `{code.Method.Name}`'s own lines and pass `{callee.Method.Name}` the values.");
            return "default";
        }

        // A method the simulation runs for objects that reads the devices says nothing of who owns them: the hint.
        // An object nobody owns reads the host's, which is right for a game of one player and for what the host
        // steers, and wrong for a player's own object in a game of several.
        // `bindings` is what the method is handed, as written: its filters among them.
        void OwnerHint(IMethodSymbol method, SyntaxToken at, string kind, List<string> bindings)
        {
            var f = code;
            // Devices the code takes as a parameter of its own (the static spelling) are read knowingly, and so is an
            // input it takes; what it asks of the screen is read from the input like the devices (Identity.Screen)
            if (f == null || !(f.Devices && f.DevicesParameter == null || f.Screen && f.InputParameter == null) || kind != "system" && kind != "event" || MaxPlayers() == 1)
                return;
            if (bindings.Any(b => b == "with Owner" || b.StartsWith("Owner ", StringComparison.Ordinal) || b.StartsWith("mut Owner ", StringComparison.Ordinal)))
                return;
            string read = f.ReadsDevices && f.DevicesAt != null ? Brief(f.DevicesAt.Parent is InvocationExpressionSyntax call ? call : f.DevicesAt) : null;
            string reads = read != null ? $"reads player input (`{read}`)"
                : f.ReadsScreen && f.ScreenAt != null && ScreenActs(f) ? $"reads player input (`{Brief(f.ScreenAt)}`)"
                : f.ReadsScreen && f.ScreenAt != null ? $"uses the player's camera and screen (`{Brief(f.ScreenAt)}`)"
                : "reads player input (in a method it calls)";
            // The method that hears the game's callbacks is none the game wrote: the subscription is
            if (f.ReadsScreen && f.ScreenAt is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax told } heard && told.Expression.ToString().EndsWith("ActionCallbacks", StringComparison.Ordinal))
            {
                Report(at, "PCS0935", $"`{Brief(heard.ArgumentList.Arguments[0].Expression)}.{told.Name.Identifier.ValueText.ToLowerInvariant()}` is heard for the object's owner, but it may have none and would get the host's input. Give it one where it spawns, like `player.GiveOwnership(joined.player);`, and mark a [Simulate] method of `{method.ContainingType.Name}` `[With<Owner>]`, which limits its callbacks to owned objects too. For a single-player game, set `[assembly: Settings(maxPlayers = 1)]`.");
                return;
            }
            bool forObjects = f.Identity != null || method.Parameters.Any(p => IsComponent(p.Type) || IsIdentity(p.Type)) || bindings.Any(b => b.StartsWith("with ", StringComparison.Ordinal));
            if (!forObjects)
            {
                Report(at, "PCS0935", $"`{method.Name}` {reads} but runs for no object, so it gets the host's input on every machine. For each player's input, read it in a method of the player's own object.");
                return;
            }
            Report(at, "PCS0935", $"`{method.Name}` {reads}, but its object may have no owner and would get the host's input. Spawn it with `new Owner {{ player = joined.player }}` and mark `{method.Name}` `[With<Owner>]`. For a single-player game, set `[assembly: Settings(maxPlayers = 1)]`.");
        }

        // The most players a match takes, where the game's settings say: 0 where they don't.
        int MaxPlayers()
        {
            foreach (var attribute in compilation.Assembly.GetAttributes().Where(a => a.AttributeClass?.Name == "SettingsAttribute" && IsApiSpace(a.AttributeClass.ContainingNamespace)))
                foreach (var named in attribute.NamedArguments)
                    if (named.Key == "maxPlayers" && named.Value.Value is int players)
                        return players;
            return 0;
        }

        // Whether what a line asks of Unity takes a place on the screen (`cam.ScreenPointToRay(Input.mousePosition)`)
        static bool ReadsScreen(SyntaxNode asked, CachedModel m)
        {
            foreach (var access in asked.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>())
            {
                if (!(m.GetSymbolInfo(access).Symbol is IPropertySymbol read) || !(read.ContainingType is INamedTypeSymbol owner))
                    continue;
                if (read.Name == "mousePosition" && IsUnityInput(owner) || read.Name == "position" && InInputSystem(owner) && (owner.Name == "Pointer" || owner.Name == "Mouse" || owner.Name == "TouchControl")
                    || (read.Name == "position" || read.Name == "rawPosition") && IsUnityTouch(owner))
                    return true;
            }
            return false;
        }

        // ---- The names ----

        // Every key and button the simulation's devices have of Unity's: its KeyCode, what the Input Manager and
        // `Input.GetKey("left shift")` call it, and its name after `devices.`. Joystick buttons are a gamepad's, by their
        // numbers on the pad Unity's defaults are written for. The rows are written from every engine's one table
        // (tools/keys.mjs).
        static readonly (string Code, string Named, string Part)[] UnityKeys =
        {
            // <embed_api unityLower>
            ("A", "a", "keyboard.a"), ("B", "b", "keyboard.b"), ("C", "c", "keyboard.c"), ("D", "d", "keyboard.d"),
            ("E", "e", "keyboard.e"), ("F", "f", "keyboard.f"), ("G", "g", "keyboard.g"), ("H", "h", "keyboard.h"),
            ("I", "i", "keyboard.i"), ("J", "j", "keyboard.j"), ("K", "k", "keyboard.k"), ("L", "l", "keyboard.l"),
            ("M", "m", "keyboard.m"), ("N", "n", "keyboard.n"), ("O", "o", "keyboard.o"), ("P", "p", "keyboard.p"),
            ("Q", "q", "keyboard.q"), ("R", "r", "keyboard.r"), ("S", "s", "keyboard.s"), ("T", "t", "keyboard.t"),
            ("U", "u", "keyboard.u"), ("V", "v", "keyboard.v"), ("W", "w", "keyboard.w"), ("X", "x", "keyboard.x"),
            ("Y", "y", "keyboard.y"), ("Z", "z", "keyboard.z"), ("Alpha0", "0", "keyboard.digit0"),
            ("Alpha1", "1", "keyboard.digit1"), ("Alpha2", "2", "keyboard.digit2"),
            ("Alpha3", "3", "keyboard.digit3"), ("Alpha4", "4", "keyboard.digit4"),
            ("Alpha5", "5", "keyboard.digit5"), ("Alpha6", "6", "keyboard.digit6"),
            ("Alpha7", "7", "keyboard.digit7"), ("Alpha8", "8", "keyboard.digit8"),
            ("Alpha9", "9", "keyboard.digit9"), ("Space", "space", "keyboard.space"),
            ("Return", "return", "keyboard.enter"), ("Escape", "escape", "keyboard.escape"),
            ("Tab", "tab", "keyboard.tab"), ("Backspace", "backspace", "keyboard.backspace"),
            ("Insert", "insert", "keyboard.insert"), ("Delete", "delete", "keyboard.delete"),
            ("Home", "home", "keyboard.home"), ("End", "end", "keyboard.end"),
            ("PageUp", "page up", "keyboard.pageUp"), ("PageDown", "page down", "keyboard.pageDown"),
            ("UpArrow", "up", "keyboard.upArrow"), ("DownArrow", "down", "keyboard.downArrow"),
            ("LeftArrow", "left", "keyboard.leftArrow"), ("RightArrow", "right", "keyboard.rightArrow"),
            ("LeftShift", "left shift", "keyboard.leftShift"), ("RightShift", "right shift", "keyboard.rightShift"),
            ("LeftControl", "left ctrl", "keyboard.leftCtrl"), ("RightControl", "right ctrl", "keyboard.rightCtrl"),
            ("LeftAlt", "left alt", "keyboard.leftAlt"), ("RightAlt", "right alt", "keyboard.rightAlt"),
            ("CapsLock", "caps lock", "keyboard.capsLock"), ("F1", "f1", "keyboard.f1"),
            ("F2", "f2", "keyboard.f2"), ("F3", "f3", "keyboard.f3"), ("F4", "f4", "keyboard.f4"),
            ("F5", "f5", "keyboard.f5"), ("F6", "f6", "keyboard.f6"), ("F7", "f7", "keyboard.f7"),
            ("F8", "f8", "keyboard.f8"), ("F9", "f9", "keyboard.f9"), ("F10", "f10", "keyboard.f10"),
            ("F11", "f11", "keyboard.f11"), ("F12", "f12", "keyboard.f12"), ("Minus", "-", "keyboard.minus"),
            ("Equals", "=", "keyboard.equals"), ("LeftBracket", "[", "keyboard.leftBracket"),
            ("RightBracket", "]", "keyboard.rightBracket"), ("Backslash", "\\", "keyboard.backslash"),
            ("Semicolon", ";", "keyboard.semicolon"), ("Quote", "'", "keyboard.quote"),
            ("Comma", ",", "keyboard.comma"), ("Period", ".", "keyboard.period"), ("Slash", "/", "keyboard.slash"),
            ("BackQuote", "`", "keyboard.backquote"), ("Keypad0", "[0]", "keyboard.numpad0"),
            ("Keypad1", "[1]", "keyboard.numpad1"), ("Keypad2", "[2]", "keyboard.numpad2"),
            ("Keypad3", "[3]", "keyboard.numpad3"), ("Keypad4", "[4]", "keyboard.numpad4"),
            ("Keypad5", "[5]", "keyboard.numpad5"), ("Keypad6", "[6]", "keyboard.numpad6"),
            ("Keypad7", "[7]", "keyboard.numpad7"), ("Keypad8", "[8]", "keyboard.numpad8"),
            ("Keypad9", "[9]", "keyboard.numpad9"), ("KeypadEnter", "enter", "keyboard.numpadEnter"),
            ("KeypadPlus", "[+]", "keyboard.numpadPlus"), ("KeypadMinus", "[-]", "keyboard.numpadMinus"),
            ("KeypadMultiply", "[*]", "keyboard.numpadMultiply"), ("KeypadDivide", "[/]", "keyboard.numpadDivide"),
            ("KeypadPeriod", "[.]", "keyboard.numpadPeriod"), ("Mouse0", "mouse 0", "mouse.left"),
            ("Mouse1", "mouse 1", "mouse.right"), ("Mouse2", "mouse 2", "mouse.middle"),
            ("Mouse3", "mouse 3", "mouse.back"), ("Mouse4", "mouse 4", "mouse.forward"),
            ("JoystickButton0", "joystick button 0", "gamepad.buttonSouth"),
            ("JoystickButton1", "joystick button 1", "gamepad.buttonEast"),
            ("JoystickButton2", "joystick button 2", "gamepad.buttonWest"),
            ("JoystickButton3", "joystick button 3", "gamepad.buttonNorth"),
            ("JoystickButton4", "joystick button 4", "gamepad.leftShoulder"),
            ("JoystickButton5", "joystick button 5", "gamepad.rightShoulder"),
            ("JoystickButton6", "joystick button 6", "gamepad.select"),
            ("JoystickButton7", "joystick button 7", "gamepad.start"),
            ("JoystickButton8", "joystick button 8", "gamepad.leftStickButton"),
            ("JoystickButton9", "joystick button 9", "gamepad.rightStickButton"),
            // </embed_api>
        };

        static readonly Dictionary<string, string> KeyByCode = UnityKeys.ToDictionary(k => k.Code, k => k.Part, StringComparer.Ordinal);
        static readonly Dictionary<string, string> KeyByName = UnityKeys.Select(k => (k.Named, k.Part))
            // A button of the first joystick is the one pad's a player's machine reads
            .Concat(UnityKeys.Where(k => k.Named.StartsWith("joystick ", StringComparison.Ordinal)).Select(k => ("joystick 1 " + k.Named.Substring(9), k.Part)))
            .ToDictionary(k => k.Item1, k => k.Item2, StringComparer.Ordinal);

        static string[] PartsOf(string device) =>
            UnityKeys.Where(k => k.Part.StartsWith(device, StringComparison.Ordinal)).Select(k => k.Part.Substring(device.Length)).ToArray();
        static readonly HashSet<string> PurrKeys = new HashSet<string>(PartsOf("keyboard."), StringComparer.Ordinal);
        static readonly string[] MouseButtons = PartsOf("mouse."); // By Unity's number

        static string Camel(string name) => name.Length == 0 ? name : char.ToLowerInvariant(name[0]) + name.Substring(1);

        // The button a `KeyCode` names, after `devices.`: a key, a mouse button or a gamepad's. Null for one the
        // simulation's devices have none of.
        static string KeyOf(string code) => KeyByCode.TryGetValue(code, out var part) ? part : null;

        // ...and the one a key's name names, as `Input.GetKey("left shift")` takes it
        static string KeyNamed(string name) => KeyByName.TryGetValue(name, out var part) ? part : null;

        // The keys `KeyCode.Alpha0 + n` and the like count through: Unity's first of the run, and the simulation's keys
        static readonly (string Name, string First, string[] Keys)[] KeyRuns =
        {
            ("Digit", "Alpha0", Enumerable.Range(0, 10).Select(n => "digit" + n).ToArray()),
            ("Numpad", "Keypad0", Enumerable.Range(0, 10).Select(n => "numpad" + n).ToArray()),
            ("Function", "F1", Enumerable.Range(1, 12).Select(n => "f" + n).ToArray()),
            ("Letter", "A", Enumerable.Range(0, 26).Select(n => ((char)('a' + n)).ToString()).ToArray()),
        };

        static string EdgeName(string edge) => edge == "pressed" ? "" : char.ToUpperInvariant(edge[0]) + edge.Substring(1);

        // The function that reads one key of a run by its number, written once into the output: it is handed the
        // keyboard and reads the run's keys alone, so those are what the input sends.
        string KeyRunHelper((string Name, string First, string[] Keys) run, string edge)
        {
            string name = "UnityInput" + run.Name + EdgeName(edge);
            if (helpers.ContainsKey(name))
                return name;
            var text = new StringBuilder();
            text.Append("// Unity's `KeyCode." + run.First + " + n`: the key the number names, " + (edge == "pressed" ? "held" : edge == "down" ? "as it goes down" : "as it goes up") + ", and none for a number past the last.\n");
            text.Append("bool " + name + "(Keyboard keys, int n)\n{\n    switch (n)\n    {\n");
            for (int i = 0; i < run.Keys.Length; i++)
                text.Append("        case " + i + ": return keys." + run.Keys[i] + "." + edge + ";\n");
            text.Append("        default: return false;\n    }\n}\n");
            helpers[name] = text.ToString();
            return name;
        }

        // ...and the one that reads a mouse button by Unity's number
        string MouseHelper(string edge)
        {
            string name = "UnityInputMouseButton" + EdgeName(edge);
            if (helpers.ContainsKey(name))
                return name;
            var text = new StringBuilder();
            text.Append("// Unity's mouse buttons by number (0 left, 1 right, 2 middle, 3 back, 4 forward), " + (edge == "pressed" ? "held" : edge == "down" ? "as one goes down" : "as one goes up") + "; none for any other number.\n");
            text.Append("bool " + name + "(Mouse mouse, int button)\n{\n    switch (button)\n    {\n");
            for (int i = 0; i < MouseButtons.Length; i++)
                text.Append("        case " + i + ": return mouse." + MouseButtons[i] + "." + edge + ";\n");
            text.Append("        default: return false;\n    }\n}\n");
            helpers[name] = text.ToString();
            return name;
        }

        // ---- A read, written ----

        // An expression that reads the devices, as the simulation reads them; null for any other.
        string DevicesRead(ExpressionSyntax e)
        {
            // What the code asks of the player's camera and screen: a field of the player's input (Identity.Screen)
            if (ScreenRead(e) is string screen)
                return screen;
            if (e is InvocationExpressionSyntax turning && ScreenTurn(turning) is string turned)
                return turned;
            switch (e)
            {
                case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax || call.Expression is MemberBindingExpressionSyntax:
                {
                    if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                        return null;
                    if (IsUnityInput(method.ContainingType))
                        return InputCall(call, method);
                    return InInputSystem(method.ContainingType) ? ControlCall(call, method) : null;
                }
                case MemberAccessExpressionSyntax m:
                {
                    var symbol = model.GetSymbolInfo(m).Symbol;
                    // A KeyCode as a value is its number, as it is in Unity; where one is kept, its type says what
                    // to write instead (KeyKept)
                    if (symbol is IFieldSymbol key && key.HasConstantValue && key.ContainingType is INamedTypeSymbol codes && codes.Name == "KeyCode" && IsUnity(codes))
                        return Convert.ToInt32(key.ConstantValue).ToString(CultureInfo.InvariantCulture);
                    // ...and so is a touch's phase (Identity.Touch)
                    if (symbol is IFieldSymbol phase && phase.HasConstantValue && IsTouchPhase(phase.ContainingType))
                        return FingerPhaseValue(phase);
                    // `Input.GetTouch(0).phase`, `touch.fingerId`: a finger's (Identity.Touch)
                    if (symbol is IPropertySymbol finger && IsUnityTouch(finger.ContainingType))
                        return FingerMember(m, symbol);
                    // `Input.touches.Length`: the fingers there are
                    if (symbol is IPropertySymbol length && length.Name == "Length" && Strip(m.Expression) is MemberAccessExpressionSyntax all
                        && model.GetSymbolInfo(all).Symbol is IPropertySymbol touches && IsUnityInput(touches.ContainingType) && touches.Name == "touches")
                        return FingerLength(m);
                    if (symbol == null || symbol is IMethodSymbol || symbol is INamedTypeSymbol || !ReadsDevices(symbol))
                        return null;
                    return IsUnityInput(symbol.ContainingType) ? InputMember(m, symbol) : ControlMember(m, symbol);
                }
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(b.Left) != IsNull(b.Right):
                {
                    var asked = IsNull(b.Left) ? b.Right : b.Left;
                    return InInputSystem(model.GetTypeInfo(asked).Type) ? DeviceThere(b, asked) : null;
                }
                // `Keyboard.current?.spaceKey.isPressed`: a device that may be missing, which the simulation's never is
                case ConditionalAccessExpressionSyntax maybe when InInputSystem(model.GetTypeInfo(maybe.Expression).Type):
                    return RefuseAt(e, "PCS0510", MissingDevice(e));
                // A device or a control as a value on its own: handed to a method, kept in a field, returned
                case IdentifierNameSyntax _:
                case ElementAccessExpressionSyntax _:
                    // A finger as a value (Identity.Touch)
                    if (IsUnityTouch(model.GetTypeInfo(e).Type) && !(model.GetSymbolInfo(e).Symbol is INamedTypeSymbol))
                        return RefuseAt(e, "PCS0510", FingerValue(e));
                    if (!InInputSystem(model.GetTypeInfo(e).Type) || model.GetSymbolInfo(e).Symbol is INamedTypeSymbol)
                        return null;
                    return RefuseAt(e, "PCS0510", $"`{e}` can't be used as a value. Read what you need from it (`{e}.isPressed`, `{e}.ReadValue()`), or keep the device in a local: `var keys = Keyboard.current;`");
            }
            return null;
        }

        // What is said where a place on the screen is asked for by the simulation's code in a way the lowering can't
        // send (Identity.Screen sends the rest).
        const string ScreenAdvice =
            "Ask the camera on its own line: `Ray ray = Camera.main.ScreenPointToRay(Input.mousePosition);`. Use only `Camera.main`, the pointer, the screen size and numbers in it.";

        // ...and where a device is read through `?.`
        static string MissingDevice(SyntaxNode e) =>
            $"Remove the `?.` from `{Brief(e)}`. Devices are never null in simulated code. To check for a gamepad, use `Gamepad.current != null`.";

        // Whether the code being written is this machine's alone (a [View] method, and what only those call)
        bool OnThisMachine => code != null && code.Local && !code.Match;

        string InputMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            string what = "Input." + symbol.Name;
            switch (symbol.Name)
            {
                case "mousePosition":
                {
                    if (!OnThisMachine)
                        return RefuseAt(m, "PCS0510", $"`{what}` is a position on this machine's screen. {ScreenAdvice}");
                    string devices = DevicesHere(m, what);
                    return devices == null ? "default" : "float3(" + devices + ".mouse.position.x, " + devices + ".mouse.position.y, 0.0)";
                }
                case "mouseScrollDelta":
                {
                    string devices = DevicesHere(m, what);
                    return devices == null ? "default" : devices + ".mouse.scroll";
                }
                case "anyKey": case "anyKeyDown":
                    return RefuseAt(m, "PCS0510", $"`{what}` can't be used in simulated code. Name the keys (`Input.GetKeyDown(KeyCode.Space)`), or check it in a [View] method.");
                case "inputString":
                    return RefuseAt(m, "PCS0510", $"`{what}` can't be read in simulated code. Read the text in plain C# and send it with a [Command].");
                // The screen's fingers (Identity.Touch)
                case "touchCount": case "touches": case "touchSupported": case "multiTouchEnabled":
                    return FingerInput(m, symbol);
                case "acceleration": case "gyro": case "compass":
                    return RefuseAt(m, "PCS0510", $"`{what}` can't be read in simulated code. Read it in plain C# and send it with a [Command], or sample it in an `IInput` struct.");
            }
            return RefuseAt(m, "PCS0510", $"`{what}` isn't available in simulated code. Use `Input.GetKey`, `Input.GetMouseButton`, `Input.GetAxisRaw`, `Input.mouseScrollDelta` or `Input.GetTouch`, or read it in plain C# and send it with a [Command].");
        }

        string InputCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name, what = "Input." + name;
            var arguments = call.ArgumentList.Arguments;
            string edge = name.EndsWith("Down", StringComparison.Ordinal) ? "down" : name.EndsWith("Up", StringComparison.Ordinal) ? "up" : "pressed";
            switch (name)
            {
                case "GetKey": case "GetKeyDown": case "GetKeyUp":
                    return arguments.Count == 1 ? KeyRead(call, arguments[0].Expression, edge, what) : null;
                case "GetMouseButton": case "GetMouseButtonDown": case "GetMouseButtonUp":
                {
                    if (arguments.Count != 1)
                        return null;
                    var which = model.GetConstantValue(arguments[0].Expression);
                    if (which.HasValue && which.Value is int number && (number < 0 || number >= MouseButtons.Length))
                        return RefuseAt(call, "PCS0510", $"`{what}({number})` isn't a supported mouse button. Use 0 (left), 1 (right), 2 (middle), 3 (back) or 4 (forward).");
                    string devices = DevicesHere(call, what);
                    if (devices == null)
                        return "default";
                    if (which.HasValue && which.Value is int button)
                        return devices + ".mouse." + MouseButtons[button] + "." + edge;
                    return MouseHelper(edge) + "(" + devices + ".mouse, " + Expression(arguments[0].Expression) + ")";
                }
                case "GetButton": case "GetButtonDown": case "GetButtonUp":
                {
                    if (arguments.Count != 1)
                        return null;
                    // A field that holds the name, set in the Inspector (Identity.AxisFields)
                    if (TagFieldOf(arguments[0].Expression) is IFieldSymbol buttonField)
                        return AxisFieldRead(call, arguments[0].Expression, buttonField, edge == "pressed" ? "held" : edge, what);
                    if (!(model.GetConstantValue(arguments[0].Expression) is var named && named.HasValue && named.Value is string button))
                        return RefuseAt(call, "PCS0510", $"`{what}` needs a fixed button name. Use a literal (`{what}(\"Jump\")`) or a field set in the Inspector (`public string fireButton = \"Fire1\";`).");
                    // A name of the project's Input Manager (Identity.Axes)
                    return AxisNamed(call, button, edge == "pressed" ? "held" : edge, what);
                }
                case "GetAxis": case "GetAxisRaw":
                {
                    if (arguments.Count != 1)
                        return null;
                    if (TagFieldOf(arguments[0].Expression) is IFieldSymbol axisField)
                        return AxisFieldRead(call, arguments[0].Expression, axisField, "raw", what);
                    if (!(model.GetConstantValue(arguments[0].Expression) is var named && named.HasValue && named.Value is string axis))
                        return RefuseAt(call, "PCS0510", $"`{what}` needs a fixed axis name. Use a literal (`{what}(\"Horizontal\")`) or a field set in the Inspector (`public string moveAxis = \"Horizontal\";`).");
                    string read = AxisNamed(call, axis, "raw", what);
                    // Unity eases an axis the keys give toward where they point; this is where they point
                    if (name == "GetAxis" && read != "default" && AxisEased(axis))
                        Report(call, "PCS0934", $"`Input.GetAxis(\"{axis}\")` isn't smoothed in simulated code. Use `GetAxisRaw`, or smooth it yourself: `move = Mathf.MoveTowards(move, Input.GetAxisRaw(\"{axis}\"), 3 * Match.deltaTime);`");
                    return read;
                }
                // A finger as a value: what is read of one is read where it is (Identity.Touch)
                case "GetTouch":
                    return RefuseAt(call, "PCS0510", FingerValue(call));
            }
            return RefuseAt(call, "PCS0510", $"`{what}` isn't available in simulated code. Use `Input.GetKey`, `Input.GetMouseButton`, `Input.GetButton` or `Input.GetAxisRaw`, or read it in plain C# and send it with a [Command].");
        }

        // `Input.GetKey(key)` for each way a key is written: a KeyCode by name, a key's name, a run of keys counted
        // through (`KeyCode.Alpha1 + i`).
        string KeyRead(InvocationExpressionSyntax call, ExpressionSyntax key, string edge, string what)
        {
            var type = model.GetTypeInfo(key).Type as INamedTypeSymbol;
            var constant = model.GetConstantValue(key);
            if (constant.HasValue && constant.Value is string named)
            {
                if (!(KeyNamed(named) is string by))
                    return RefuseAt(call, "PCS0510", $"\"{named}\" isn't a supported key name. Use a `KeyCode`: `{what}(KeyCode.Space)`.");
                string devices = DevicesHere(call, what);
                return devices == null ? "default" : devices + "." + by + "." + edge;
            }
            if (type == null || type.Name != "KeyCode" || !IsUnity(type))
                return RefuseAt(call, "PCS0510", $"`{what}` needs a fixed key. Use a `KeyCode`: `{what}(KeyCode.Space)`.");
            if (constant.HasValue)
            {
                string member = CodeName(type, Convert.ToInt32(constant.Value));
                if (member == null || !(KeyOf(member) is string part))
                    return RefuseAt(call, "PCS0510", $"`{key}` isn't supported in simulated code. {KeysThere}");
                string devices = DevicesHere(call, what);
                return devices == null ? "default" : devices + "." + part + "." + edge;
            }
            // `KeyCode.Alpha1 + i`, `(KeyCode)((int)KeyCode.Alpha1 + i)`: a key of a run, by its number
            var worked = Strip(key);
            if (worked is CastExpressionSyntax cast)
                worked = Strip(cast.Expression);
            if (worked is BinaryExpressionSyntax sum && sum.IsKind(SyntaxKind.AddExpression))
            {
                var left = model.GetConstantValue(sum.Left);
                var right = model.GetConstantValue(sum.Right);
                var from = left.HasValue ? left : right;
                var counted = left.HasValue ? sum.Right : sum.Left;
                if (from.HasValue && left.HasValue != right.HasValue)
                {
                    int start = Convert.ToInt32(from.Value);
                    foreach (var run in KeyRuns)
                    {
                        int first = CodeValue(type, run.First);
                        if (first < 0 || start < first || start >= first + run.Keys.Length)
                            continue;
                        string devices = DevicesHere(call, what);
                        if (devices == null)
                            return "default";
                        string index = Expression(counted);
                        if (!(Strip(counted) is IdentifierNameSyntax || Strip(counted) is LiteralExpressionSyntax || Strip(counted) is MemberAccessExpressionSyntax))
                            index = "(" + index + ")";
                        // Unity's run of function keys starts at F1, which is the first here too
                        return KeyRunHelper(run, edge) + "(" + devices + ".keyboard, " + (start == first ? index : (start - first) + " + " + index) + ")";
                    }
                }
            }
            // A KeyCode field of a simulated class, set in the Inspector: the keys it can be (Identity.Keys)
            if (KeyFieldOf(key) is IFieldSymbol keyField)
                return KeyFieldRead(call, key, keyField, edge, what);
            string example = model.GetSymbolInfo(Strip(key)).Symbol is ISymbol field && (field is IFieldSymbol || field is IPropertySymbol || field is ILocalSymbol || field is IParameterSymbol) ? field.Name : "key";
            return RefuseAt(call, "PCS0510", $"`{what}` needs a known key. Use a fixed one (`{what}(KeyCode.Space)`), a `KeyCode` field set in the Inspector, or test each: `{example} == KeyCode.E ? {what}(KeyCode.E) : {what}(KeyCode.F)`.");
        }

        // What is said where code gives a field read as a key one chosen while the game runs (Identity.Keys)
        const string KeyKept =
            "Assign a fixed key (`useKey = KeyCode.F;`) or set it in the Inspector. If players can rebind it, read the key in plain C# and call a [Command], or sample it in an `IInput` struct.";

        // A KeyCode's name by its number, and its number by its name: Unity's own, as the compilation has them
        static string CodeName(INamedTypeSymbol codes, int value) =>
            codes.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => f.HasConstantValue && Convert.ToInt32(f.ConstantValue) == value)?.Name;

        static int CodeValue(INamedTypeSymbol codes, string name) =>
            codes.GetMembers(name).OfType<IFieldSymbol>().FirstOrDefault(f => f.HasConstantValue) is IFieldSymbol found ? Convert.ToInt32(found.ConstantValue) : -1;

        // ---- The Input System's devices and controls ----

        enum Control { None, Keyboard, Mouse, Gamepad, Pointer, Button, Trigger, Vector, Screen, Stick, Axis, Dpad, Touchscreen, Touch, Touches, Integer, TouchPhase }

        // The part of the devices an expression of the Input System's names (`Keyboard.current.spaceKey` is
        // `devices.keyboard.space`), and what kind of part. Null, with the refusal said, for one it has none of.
        string ControlOf(ExpressionSyntax e, out Control kind)
        {
            kind = Control.None;
            e = Strip(e);
            var symbol = model.GetSymbolInfo(e).Symbol;
            switch (e)
            {
                // A local that names a device or a control: what it was given
                case IdentifierNameSyntax _ when symbol is ILocalSymbol local:
                    // `foreach (var touch in Touchscreen.current.touches)`: the loop's own name for each (Identity.Touch)
                    if (systemFingerLoops.TryGetValue(local, out var finger))
                    {
                        kind = Control.Touch;
                        return finger;
                    }
                    if (DeviceNamed(local) is ExpressionSyntax given)
                        return ControlOf(given, out kind);
                    // Said where the local is declared (DevicesStatement), once
                    if (!givenTwice.Contains(local))
                        RefuseAt(e, "PCS0510", GivenTwice(local));
                    return null;
                case MemberAccessExpressionSyntax m when symbol is IPropertySymbol current && current.IsStatic && current.Name == "current":
                {
                    string devices = DevicesHere(e, e.ToString());
                    if (devices == null)
                        return null;
                    switch (current.ContainingType.Name)
                    {
                        case "Keyboard": kind = Control.Keyboard; return devices + ".keyboard";
                        case "Mouse": kind = Control.Mouse; return devices + ".mouse";
                        case "Gamepad": kind = Control.Gamepad; return devices + ".gamepad";
                        case "Pointer": kind = Control.Pointer; return devices + ".pointer";
                        case "Touchscreen": kind = Control.Touchscreen; return devices + ".touchscreen";
                    }
                    RefuseAt(e, "PCS0510", $"`{e}` isn't supported in simulated code. Use `Keyboard.current`, `Mouse.current`, `Gamepad.current`, `Pointer.current` or `Touchscreen.current`.");
                    return null;
                }
                case MemberAccessExpressionSyntax m when symbol is IPropertySymbol:
                {
                    string on = ControlOf(m.Expression, out var of);
                    return on == null ? null : Part(m, on, of, symbol.Name, out kind);
                }
                // `Keyboard.current[Key.Space]`
                case ElementAccessExpressionSyntax element when element.ArgumentList.Arguments.Count == 1:
                {
                    string on = ControlOf(element.Expression, out var of);
                    if (on == null)
                        return null;
                    var asked = element.ArgumentList.Arguments[0].Expression;
                    // `Touchscreen.current.touches[i]`: a finger by its slot (Identity.Touch)
                    if (of == Control.Touches)
                    {
                        kind = Control.Touch;
                        return on + "[" + Expression(asked) + "]";
                    }
                    string key = of == Control.Keyboard && model.GetConstantValue(asked).HasValue && model.GetSymbolInfo(Strip(asked)).Symbol is IFieldSymbol member ? Camel(member.Name) : null;
                    if (key == null || !PurrKeys.Contains(key))
                    {
                        RefuseAt(e, "PCS0510", key == null
                            ? $"`{e}` needs a fixed key. Use `Keyboard.current[Key.Space]` or `Keyboard.current.spaceKey`."
                            : $"`{asked}` isn't supported in simulated code. Use a physical key, like `Keyboard.current.spaceKey`.");
                        return null;
                    }
                    kind = Control.Button;
                    return on + "." + key;
                }
            }
            RefuseAt(e, "PCS0510", $"Read `{Brief(e)}` straight from its device (`Keyboard.current.spaceKey`), or from a local that holds the device: `var keys = Keyboard.current;`");
            return null;
        }

        // The locals of the Input System's types that are given a device more than once, each said where it is
        // declared and nowhere else
        readonly HashSet<ILocalSymbol> givenTwice = new HashSet<ILocalSymbol>(SymbolEqualityComparer.Default);

        static string GivenTwice(ILocalSymbol local) =>
            $"`{local.Name}` is given a second device further down. Give it one, where it's declared (`var {local.Name} = Keyboard.current;`), and use another local for the other.";

        // What a local that names a device or a control was given, where that is all it is ever given.
        ExpressionSyntax DeviceNamed(ILocalSymbol local)
        {
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared) || declared.Initializer == null)
                return null;
            var body = declared.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AccessorDeclarationSyntax || a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax);
            var tree = ModelOf(declared);
            foreach (var set in (body ?? declared.Parent).Under<AssignmentExpressionSyntax>())
                if (Strip(set.Left) is IdentifierNameSyntax id && id.Identifier.ValueText == local.Name && Same(tree.GetSymbolInfo(id).Symbol, local))
                    return null;
            return declared.Initializer.Value;
        }

        static readonly Dictionary<string, string> MouseParts = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["leftButton"] = "left", ["rightButton"] = "right", ["middleButton"] = "middle", ["backButton"] = "back", ["forwardButton"] = "forward", ["press"] = "left",
        };

        static readonly Dictionary<string, string> GamepadParts = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["buttonSouth"] = "buttonSouth", ["buttonEast"] = "buttonEast", ["buttonWest"] = "buttonWest", ["buttonNorth"] = "buttonNorth",
            ["aButton"] = "buttonSouth", ["bButton"] = "buttonEast", ["xButton"] = "buttonWest", ["yButton"] = "buttonNorth",
            ["crossButton"] = "buttonSouth", ["circleButton"] = "buttonEast", ["squareButton"] = "buttonWest", ["triangleButton"] = "buttonNorth",
            ["leftShoulder"] = "leftShoulder", ["rightShoulder"] = "rightShoulder", ["leftStickButton"] = "leftStickButton", ["rightStickButton"] = "rightStickButton",
            ["startButton"] = "start", ["selectButton"] = "select",
        };

        // A member of a device or of a control: the part it is, and its kind.
        string Part(MemberAccessExpressionSyntax at, string on, Control of, string name, out Control kind)
        {
            kind = Control.None;
            switch (of)
            {
                case Control.Keyboard:
                    if (name.EndsWith("Key", StringComparison.Ordinal) && PurrKeys.Contains(name.Substring(0, name.Length - 3)))
                    {
                        kind = Control.Button;
                        return on + "." + name.Substring(0, name.Length - 3);
                    }
                    RefuseAt(at, "PCS0510", name == "anyKey"
                        ? "`anyKey` can't be used in simulated code. Name the keys: `keys.spaceKey.wasPressedThisFrame || keys.enterKey.wasPressedThisFrame`."
                        : name == "shiftKey" || name == "ctrlKey" || name == "altKey"
                        ? $"`{name}` is two keys. Check each: `keys.left{Capitalize(name.Substring(0, name.Length - 3))}Key.isPressed || keys.right{Capitalize(name.Substring(0, name.Length - 3))}Key.isPressed`."
                        : $"`{name}` isn't supported in simulated code. Use a physical key, like `keys.spaceKey`.");
                    return null;
                case Control.Mouse:
                case Control.Pointer:
                    if (of == Control.Mouse && MouseParts.TryGetValue(name, out var button))
                    {
                        kind = Control.Button;
                        return on + "." + button;
                    }
                    switch (name)
                    {
                        case "press": kind = Control.Button; return on + ".press";
                        case "delta": kind = Control.Vector; return on + ".delta";
                        case "scroll" when of == Control.Mouse: kind = Control.Vector; return on + ".scroll";
                        case "position": kind = Control.Screen; return on + ".position";
                    }
                    break;
                case Control.Gamepad:
                    if (GamepadParts.TryGetValue(name, out var pad))
                    {
                        kind = Control.Button;
                        return on + "." + pad;
                    }
                    switch (name)
                    {
                        case "leftStick": case "rightStick": kind = Control.Stick; return on + "." + name;
                        case "leftTrigger": case "rightTrigger": kind = Control.Trigger; return on + "." + name;
                        case "dpad": kind = Control.Dpad; return on + ".dpad";
                    }
                    break;
                case Control.Vector:
                case Control.Screen:
                case Control.Stick:
                    if (name == "x" || name == "y")
                    {
                        kind = of == Control.Screen ? Control.Screen : Control.Axis;
                        return on + "." + name;
                    }
                    if (of == Control.Stick)
                    {
                        RefuseAt(at, "PCS0510", $"A stick's `{name}` can't be read as a button. Compare its value: `leftStick.ReadValue().y > 0.5f`.");
                        return null;
                    }
                    break;
                case Control.Dpad:
                    if (name == "up" || name == "down" || name == "left" || name == "right")
                    {
                        kind = Control.Button;
                        return on + "." + name;
                    }
                    break;
                // A touch screen, and a finger of it (Identity.Touch)
                case Control.Touchscreen:
                case Control.Touch:
                    return FingerPart(at, on, of, name, out kind);
            }
            RefuseAt(at, "PCS0510", $"`{at}` isn't supported in simulated code. Use a key, a mouse button, `delta`, `scroll`, or a gamepad's sticks, triggers, buttons or `dpad`.");
            return null;
        }

        // A place on the screen read through the Input System, by the simulation's code
        string ScreenRefused(SyntaxNode at) =>
            RefuseAt(at, "PCS0510", $"`{Brief(at)}` is a position on this machine's screen. {ScreenAdvice}");

        // `control.isPressed`, `wasPressedThisFrame`, `wasReleasedThisFrame`
        string ControlMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            string name = symbol.Name;
            string edge = name == "isPressed" ? "pressed" : name == "wasPressedThisFrame" ? "down" : name == "wasReleasedThisFrame" ? "up" : null;
            // A finger's `isInProgress`, the fingers' `Count` (Identity.Touch)
            if (edge == null && (name == "isInProgress" || name == "Count"))
                return FingerControlMember(m, name);
            if (edge == null)
            {
                // A device, or a control with nothing read of it: a value the simulation has none of
                string whole = ControlOf(m, out var whatKind);
                if (whole == null)
                    return "default";
                return RefuseAt(m, "PCS0510", $"`{m}` can't be used as a value. Read what you need from it ({(whatKind == Control.Button ? "`.isPressed`, `.wasPressedThisFrame`, `.wasReleasedThisFrame`" : "`.ReadValue()`")}), or keep the device in a local: `var keys = Keyboard.current;`");
            }
            string on = ControlOf(m.Expression, out var kind);
            if (on == null)
                return "default";
            switch (kind)
            {
                case Control.Button:
                    return on + "." + edge;
                // A trigger is a number from 0 to 1, pressed from Unity's default press point
                case Control.Trigger when edge == "pressed":
                    return "(" + on + " >= 0.5)";
                case Control.Trigger:
                    return RefuseAt(m, "PCS0510", $"A trigger has no `{name}` in simulated code. Keep whether it was held in a field (`bool held = trigger.ReadValue() >= 0.5f;`) and compare it with the last tick.");
            }
            return RefuseAt(m, "PCS0510", $"`{m.Expression}` isn't a button. Read its value with `.ReadValue()`.");
        }

        // `control.ReadValue()`
        string ControlCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(call.Expression is MemberAccessExpressionSyntax m))
                return RefuseAt(call, "PCS0510", MissingDevice(call));
            if (method.Name != "ReadValue" || call.ArgumentList.Arguments.Count != 0)
                return RefuseAt(call, "PCS0510", $"`{method.Name}` isn't supported in simulated code. Use `.isPressed`, `.wasPressedThisFrame`, `.wasReleasedThisFrame` or `.ReadValue()`.");
            string on = ControlOf(m.Expression, out var kind);
            if (on == null)
                return "default";
            switch (kind)
            {
                case Control.Button:
                    return "(" + on + ".pressed ? 1.0 : 0.0)";
                case Control.Trigger: case Control.Vector: case Control.Stick: case Control.Axis:
                    return on;
                case Control.Screen:
                    return OnThisMachine ? on : FingerControlOf(m.Expression) ? RefuseAt(call, "PCS0510", $"`{Brief(call)}` is a position on this machine's screen. {FingerPlaceAdvice}") : ScreenRefused(call);
                // A finger's id, and its phase as the Input System numbers it (Identity.Touch)
                case Control.Integer:
                    return on;
                case Control.TouchPhase:
                    return FingerHelper("SystemPhase") + "(" + on + ")";
                case Control.Dpad:
                    return "float2((" + on + ".right.pressed ? 1.0 : 0.0) - (" + on + ".left.pressed ? 1.0 : 0.0), (" + on + ".up.pressed ? 1.0 : 0.0) - (" + on + ".down.pressed ? 1.0 : 0.0))";
            }
            return RefuseAt(call, "PCS0510", $"`{m.Expression}` is a whole device. Read a part of it, like `.spaceKey.isPressed` or `.leftStick.ReadValue()`.");
        }

        // `Gamepad.current != null`: whether the device is there. A keyboard and a mouse always are, to the
        // simulation: one a machine lacks reads as nothing pressed.
        string DeviceThere(BinaryExpressionSyntax test, ExpressionSyntax asked)
        {
            bool there = test.IsKind(SyntaxKind.NotEqualsExpression);
            string on = ControlOf(asked, out var kind);
            if (on == null)
                return "default";
            if (kind == Control.Gamepad || kind == Control.Touchscreen)
                return (there ? "" : "!") + on + ".connected";
            if (kind == Control.Keyboard || kind == Control.Mouse || kind == Control.Pointer)
                return there ? "true" : "false";
            return RefuseAt(test, "PCS0510", $"`{asked}` is never null where its device is there. Test the device: `Gamepad.current != null`.");
        }

        // ---- Statements that are nothing in the simulation ----

        // A local that names a device or a control (`var keys = Keyboard.current;`): its uses are written from
        // what it was given.
        bool IsDeviceLocal(ILocalSymbol local) => local != null && InInputSystem(local.Type) && DeviceNamed(local) != null;

        // `var keys = Keyboard.current;` declares nothing the simulation keeps, and `if (keys == null) return;` of a
        // keyboard or a mouse never returns: neither is a statement of the simulation's.
        bool DevicesStatement(StatementSyntax s)
        {
            // `Ray ray = Camera.main.ScreenPointToRay(Input.mousePosition);`: a name for what the screen says (Identity.Screen)
            if (ScreenStatement(s))
                return true;
            // `Touch touch = Input.GetTouch(0);`: a name for a finger (Identity.Touch)
            if (FingerStatement(s))
                return true;
            switch (s)
            {
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 && model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol local && IsDeviceLocal(local):
                    // Said once where it can't be read at all
                    ControlOf(d.Declaration.Variables[0].Initializer.Value, out _);
                    return true;
                // A local given a device and then another: said here, and each line that gives it or reads it is nothing
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 && model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol twice && InInputSystem(twice.Type):
                    givenTwice.Add(twice);
                    Report(d.Declaration.Variables[0].Identifier, "PCS0510", GivenTwice(twice));
                    return true;
                case ExpressionStatementSyntax x when x.Expression is AssignmentExpressionSyntax set && Strip(set.Left) is IdentifierNameSyntax id
                    && model.GetSymbolInfo(id).Symbol is ILocalSymbol again && givenTwice.Contains(again):
                    return true;
                case IfStatementSyntax test when test.Else == null && Strip(test.Condition) is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.EqualsExpression) && IsNull(b.Left) != IsNull(b.Right)
                    && model.GetTypeInfo(IsNull(b.Left) ? b.Right : b.Left).Type is INamedTypeSymbol device && InInputSystem(device)
                    && (device.Name == "Keyboard" || device.Name == "Mouse" || device.Name == "Pointer"):
                    return true;
            }
            return false;
        }
    }
}
