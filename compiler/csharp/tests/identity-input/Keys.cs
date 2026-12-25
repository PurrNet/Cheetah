using PurrNet.Cheetah;
using UnityEngine;

// Every `KeyCode` the simulation's devices have a button for, and every name `Input.GetKey("...")` takes for one:
// purrc compiles what this lowers to, which holds the lowering's names to the language's. A game that reads them all
// sends the whole keyboard, 13 bytes; one reads the few it names.
public class Keys : SimulatedIdentity
{
    public int letters;
    public int digits;
    public int others;
    public int functions;
    public int keypad;
    public int buttons;
    public int named;

    // Nobody owns a `Keys`: the host's devices, in a game of one player or of several
    [Simulate] public void OnTick()                                               // expect: PCS0935
    {
        letters = 0;
        if (Input.GetKey(KeyCode.A)) letters++;
        if (Input.GetKey(KeyCode.B)) letters++;
        if (Input.GetKey(KeyCode.C)) letters++;
        if (Input.GetKey(KeyCode.D)) letters++;
        if (Input.GetKey(KeyCode.E)) letters++;
        if (Input.GetKey(KeyCode.F)) letters++;
        if (Input.GetKey(KeyCode.G)) letters++;
        if (Input.GetKey(KeyCode.H)) letters++;
        if (Input.GetKey(KeyCode.I)) letters++;
        if (Input.GetKey(KeyCode.J)) letters++;
        if (Input.GetKey(KeyCode.K)) letters++;
        if (Input.GetKey(KeyCode.L)) letters++;
        if (Input.GetKey(KeyCode.M)) letters++;
        if (Input.GetKey(KeyCode.N)) letters++;
        if (Input.GetKey(KeyCode.O)) letters++;
        if (Input.GetKey(KeyCode.P)) letters++;
        if (Input.GetKey(KeyCode.Q)) letters++;
        if (Input.GetKey(KeyCode.R)) letters++;
        if (Input.GetKey(KeyCode.S)) letters++;
        if (Input.GetKey(KeyCode.T)) letters++;
        if (Input.GetKey(KeyCode.U)) letters++;
        if (Input.GetKey(KeyCode.V)) letters++;
        if (Input.GetKey(KeyCode.W)) letters++;
        if (Input.GetKey(KeyCode.X)) letters++;
        if (Input.GetKey(KeyCode.Y)) letters++;
        if (Input.GetKey(KeyCode.Z)) letters++;

        digits = 0;
        if (Input.GetKey(KeyCode.Alpha0)) digits++;
        if (Input.GetKey(KeyCode.Alpha1)) digits++;
        if (Input.GetKey(KeyCode.Alpha2)) digits++;
        if (Input.GetKey(KeyCode.Alpha3)) digits++;
        if (Input.GetKey(KeyCode.Alpha4)) digits++;
        if (Input.GetKey(KeyCode.Alpha5)) digits++;
        if (Input.GetKey(KeyCode.Alpha6)) digits++;
        if (Input.GetKey(KeyCode.Alpha7)) digits++;
        if (Input.GetKey(KeyCode.Alpha8)) digits++;
        if (Input.GetKey(KeyCode.Alpha9)) digits++;

        others = 0;
        if (Input.GetKey(KeyCode.Space)) others++;
        if (Input.GetKey(KeyCode.Return)) others++;
        if (Input.GetKey(KeyCode.Escape)) others++;
        if (Input.GetKey(KeyCode.Tab)) others++;
        if (Input.GetKey(KeyCode.Backspace)) others++;
        if (Input.GetKey(KeyCode.Insert)) others++;
        if (Input.GetKey(KeyCode.Delete)) others++;
        if (Input.GetKey(KeyCode.Home)) others++;
        if (Input.GetKey(KeyCode.End)) others++;
        if (Input.GetKey(KeyCode.PageUp)) others++;
        if (Input.GetKey(KeyCode.PageDown)) others++;
        if (Input.GetKey(KeyCode.UpArrow)) others++;
        if (Input.GetKey(KeyCode.DownArrow)) others++;
        if (Input.GetKey(KeyCode.LeftArrow)) others++;
        if (Input.GetKey(KeyCode.RightArrow)) others++;
        if (Input.GetKey(KeyCode.LeftShift)) others++;
        if (Input.GetKey(KeyCode.RightShift)) others++;
        if (Input.GetKey(KeyCode.LeftControl)) others++;
        if (Input.GetKey(KeyCode.RightControl)) others++;
        if (Input.GetKey(KeyCode.LeftAlt)) others++;
        if (Input.GetKey(KeyCode.RightAlt)) others++;
        if (Input.GetKey(KeyCode.CapsLock)) others++;
        if (Input.GetKey(KeyCode.Minus)) others++;
        if (Input.GetKey(KeyCode.Equals)) others++;
        if (Input.GetKey(KeyCode.LeftBracket)) others++;
        if (Input.GetKey(KeyCode.RightBracket)) others++;
        if (Input.GetKey(KeyCode.Backslash)) others++;
        if (Input.GetKey(KeyCode.Semicolon)) others++;
        if (Input.GetKey(KeyCode.Quote)) others++;
        if (Input.GetKey(KeyCode.Comma)) others++;
        if (Input.GetKey(KeyCode.Period)) others++;
        if (Input.GetKey(KeyCode.Slash)) others++;
        if (Input.GetKey(KeyCode.BackQuote)) others++;

        functions = 0;
        if (Input.GetKey(KeyCode.F1)) functions++;
        if (Input.GetKey(KeyCode.F2)) functions++;
        if (Input.GetKey(KeyCode.F3)) functions++;
        if (Input.GetKey(KeyCode.F4)) functions++;
        if (Input.GetKey(KeyCode.F5)) functions++;
        if (Input.GetKey(KeyCode.F6)) functions++;
        if (Input.GetKey(KeyCode.F7)) functions++;
        if (Input.GetKey(KeyCode.F8)) functions++;
        if (Input.GetKey(KeyCode.F9)) functions++;
        if (Input.GetKey(KeyCode.F10)) functions++;
        if (Input.GetKey(KeyCode.F11)) functions++;
        if (Input.GetKey(KeyCode.F12)) functions++;

        keypad = 0;
        if (Input.GetKey(KeyCode.Keypad0)) keypad++;
        if (Input.GetKey(KeyCode.Keypad1)) keypad++;
        if (Input.GetKey(KeyCode.Keypad2)) keypad++;
        if (Input.GetKey(KeyCode.Keypad3)) keypad++;
        if (Input.GetKey(KeyCode.Keypad4)) keypad++;
        if (Input.GetKey(KeyCode.Keypad5)) keypad++;
        if (Input.GetKey(KeyCode.Keypad6)) keypad++;
        if (Input.GetKey(KeyCode.Keypad7)) keypad++;
        if (Input.GetKey(KeyCode.Keypad8)) keypad++;
        if (Input.GetKey(KeyCode.Keypad9)) keypad++;
        if (Input.GetKey(KeyCode.KeypadEnter)) keypad++;
        if (Input.GetKey(KeyCode.KeypadPlus)) keypad++;
        if (Input.GetKey(KeyCode.KeypadMinus)) keypad++;
        if (Input.GetKey(KeyCode.KeypadMultiply)) keypad++;
        if (Input.GetKey(KeyCode.KeypadDivide)) keypad++;
        if (Input.GetKey(KeyCode.KeypadPeriod)) keypad++;

        // The mouse's buttons and a gamepad's, as Unity's KeyCodes name them
        buttons = 0;
        if (Input.GetKey(KeyCode.Mouse0)) buttons++;
        if (Input.GetKey(KeyCode.Mouse1)) buttons++;
        if (Input.GetKey(KeyCode.Mouse2)) buttons++;
        if (Input.GetKey(KeyCode.Mouse3)) buttons++;
        if (Input.GetKey(KeyCode.Mouse4)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton0)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton1)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton2)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton3)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton4)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton5)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton6)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton7)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton8)) buttons++;
        if (Input.GetKey(KeyCode.JoystickButton9)) buttons++;

        // Unity's names for keys, one of each kind
        named = 0;
        if (Input.GetKey("a")) named++;
        if (Input.GetKey("1")) named++;
        if (Input.GetKey("[1]")) named++;
        if (Input.GetKey("[+]")) named++;
        if (Input.GetKey("[-]")) named++;
        if (Input.GetKey("[*]")) named++;
        if (Input.GetKey("[/]")) named++;
        if (Input.GetKey("[.]")) named++;
        if (Input.GetKey("space")) named++;
        if (Input.GetKey("return")) named++;
        if (Input.GetKey("enter")) named++;
        if (Input.GetKey("escape")) named++;
        if (Input.GetKey("tab")) named++;
        if (Input.GetKey("backspace")) named++;
        if (Input.GetKey("delete")) named++;
        if (Input.GetKey("insert")) named++;
        if (Input.GetKey("home")) named++;
        if (Input.GetKey("end")) named++;
        if (Input.GetKey("page up")) named++;
        if (Input.GetKey("page down")) named++;
        if (Input.GetKey("up")) named++;
        if (Input.GetKey("down")) named++;
        if (Input.GetKey("left")) named++;
        if (Input.GetKey("right")) named++;
        if (Input.GetKey("left shift")) named++;
        if (Input.GetKey("right shift")) named++;
        if (Input.GetKey("left ctrl")) named++;
        if (Input.GetKey("right ctrl")) named++;
        if (Input.GetKey("left alt")) named++;
        if (Input.GetKey("right alt")) named++;
        if (Input.GetKey("caps lock")) named++;
        if (Input.GetKey("f1")) named++;
        if (Input.GetKey("f12")) named++;
        if (Input.GetKey("-")) named++;
        if (Input.GetKey("=")) named++;
        if (Input.GetKey("[")) named++;
        if (Input.GetKey("]")) named++;
        if (Input.GetKey("\\")) named++;
        if (Input.GetKey(";")) named++;
        if (Input.GetKey("'")) named++;
        if (Input.GetKey(",")) named++;
        if (Input.GetKey(".")) named++;
        if (Input.GetKey("/")) named++;
        if (Input.GetKey("`")) named++;
        if (Input.GetKey("mouse 0")) named++;
        if (Input.GetKey("mouse 4")) named++;
        if (Input.GetKey("joystick button 0")) named++;
        if (Input.GetKey("joystick button 9")) named++;
    }
}
