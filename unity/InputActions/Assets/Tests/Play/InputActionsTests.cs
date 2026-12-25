using System;
using System.Collections;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.LowLevel;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

// The Input System's actions in a match that Unity runs, pressed on devices the test adds
public class InputActionsTests
{
    Keyboard keyboard;
    Mouse mouse;
    Gamepad pad;
    Tapper mine;
    int frame; // Milliseconds each frame is held up by, at least

    static T One<T>() where T : Object => Object.FindAnyObjectByType<T>(FindObjectsInactive.Include);

    void Keys(params Key[] keys) => InputSystem.QueueStateEvent(keyboard, new KeyboardState(keys));

    IEnumerator Frames(float seconds)
    {
        for (var until = Time.realtimeSinceStartup + seconds; Time.realtimeSinceStartup < until;)
        {
            if (frame > 0) Thread.Sleep(frame);
            yield return null;
        }
    }

    IEnumerator Until(Func<bool> so, string what, float seconds = 10)
    {
        for (var until = Time.realtimeSinceStartup + seconds; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what);
            if (frame > 0) Thread.Sleep(frame);
            yield return null;
        }
    }

    // The scene loaded again with a match of its own, once this player's object ticks. (A match goes on through a scene load)
    IEnumerator Plays()
    {
        InputSystem.settings.backgroundBehavior = InputSettings.BackgroundBehavior.IgnoreFocus;
#if UNITY_EDITOR
        InputSystem.settings.editorInputBehaviorInPlayMode = InputSettings.EditorInputBehaviorInPlayMode.AllDeviceInputAlwaysGoesToGameView;
#endif
        Application.runInBackground = true;
        keyboard = InputSystem.AddDevice<Keyboard>();
        mouse = InputSystem.AddDevice<Mouse>();
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        SceneManager.LoadScene("Actions");
        yield return null;
        yield return null;
        yield return Until(() => (mine = One<Tapper>()) != null && mine.isOwner && mine.ticks > 10, "this player's object: " + PurrRunner.current?.message, 30);
        yield return Frames(0.3f);
    }

    [TearDown]
    public void DevicesGo()
    {
        if (keyboard != null) InputSystem.RemoveDevice(keyboard);
        if (mouse != null) InputSystem.RemoveDevice(mouse);
        if (pad != null) InputSystem.RemoveDevice(pad);
        pad = null;
        keyboard = null;
        mouse = null;
        mine = null;
    }

    [UnityTest]
    public IEnumerator EveryTapIsHeardOnceAtAnyFrameRate([Values(0, 16, 60)] int slow)
    {
        frame = slow;
        yield return Plays();
        int pressed = mine.pressed, released = mine.released, jumped = mine.jumped;
        for (var i = 0; i < 10; i++)
        {
            Keys(Key.Space); // Down and up within a frame
            Keys();
            yield return Frames(0.12f);
            yield return Until(() => mine.released - released > i, $"tap {i + 1} of ten let go"); // One before that is the same press
        }
        yield return Frames(0.2f);
        Assert.AreEqual((10, 10, 10), (mine.pressed - pressed, mine.released - released, mine.jumped - jumped), "read down, read up, and performed");

        var held = mine.held;
        Keys(Key.Space);
        yield return Frames(0.5f);
        Keys();
        yield return Frames(0.2f);
        Assert.Greater(mine.held - held, 15, "ticks it was held for");
        Assert.AreEqual(11, mine.jumped - jumped);

        // Held, let go and pressed again within a frame: one press more
        pressed = mine.pressed;
        Keys(Key.Space);
        yield return Frames(0.3f);
        Keys();
        Keys(Key.Space);
        yield return Frames(0.3f);
        Assert.AreEqual((2, 13), (mine.pressed - pressed, mine.jumped - jumped), "held, and once more where it was let go and pressed again between two frames");
        Keys();
        yield return Frames(0.2f);
        Assert.AreEqual((2, 13), (mine.pressed - pressed, mine.jumped - jumped));

        // Each of the mouse's movements counts once, however many frames or ticks they fall in
        var look = mine.look;
        var sum = Vector2.zero;
        for (var i = 0; i < 40; i++)
        {
            var by = new Vector2(i % 5 + 1, -(i % 3));
            sum += by;
            InputSystem.QueueStateEvent(mouse, new MouseState { delta = by });
            yield return Frames(0);
            yield return null;
        }
        yield return Frames(0.3f);
        Assert.Less(Vector2.Distance(sum, mine.look - look), 0.01f, $"the mouse moved by {sum}, and {mine.look - look} was read");
    }

    // The keyboard, the mouse and the pad read themselves (Keyboard.current), with no action between
    void Buttons(bool down)
    {
        if (down) Keys(Key.T);
        else Keys();
        InputSystem.QueueStateEvent(mouse, new MouseState().WithButton(MouseButton.Right, down));
        InputSystem.QueueStateEvent(pad, new GamepadState().WithButton(GamepadButton.West, down));
    }

    [UnityTest]
    public IEnumerator EveryTapOfAKeyAMouseButtonAndAPadButtonIsHeardOnce([Values(0, 60)] int slow)
    {
        frame = slow;
        yield return Plays();
        pad = InputSystem.AddDevice<Gamepad>();
        yield return Frames(0.2f);
        int keyed = mine.keyed, clicked = mine.clicked, shot = mine.shot;
        (int, int, int) Heard() => (mine.keyed - keyed, mine.clicked - clicked, mine.shot - shot);
        for (var i = 0; i < 10; i++)
        {
            Buttons(true); // Down and up within a frame
            Buttons(false);
            yield return Frames(0.12f);
            yield return Until(() => mine.keyed - keyed > i, $"tap {i + 1} of ten");
        }
        yield return Frames(0.3f);
        Assert.AreEqual((10, 10, 10), Heard(), "taps of the key, the mouse's button and the pad's");

        // Held, let go and pressed again within a frame, and let go
        Buttons(true);
        yield return Frames(0.3f);
        Assert.AreEqual((11, 11, 11), Heard(), "one held is pressed once");
        Buttons(false);
        Buttons(true);
        yield return Frames(0.3f);
        Assert.AreEqual((12, 12, 12), Heard(), "and once more where it was let go and pressed again between two frames");
        Buttons(false);
        yield return Frames(0.2f);
        Assert.AreEqual((12, 12, 12), Heard());

        // In updates the game runs itself, after the frame was read
        Buttons(true);
        InputSystem.Update();
        Buttons(false);
        InputSystem.Update();
        yield return Frames(0.2f);
        Assert.AreEqual((13, 13, 13), Heard(), "and a tap in updates the game runs itself");
    }

    // What the runner's read of the three devices costs in a frame, and with an update of each before it: printed
    [UnityTest]
    public IEnumerator ReadingTheDevicesIsTimed()
    {
        yield return Plays();
        pad = InputSystem.AddDevice<Gamepad>();
        Buttons(true);
        yield return Frames(0.2f);
        PurrEmbedInput input = default;
        double Best(int count, Action once)
        {
            var best = double.MaxValue;
            for (var time = 0; time < 20; time++)
            {
                var from = System.Diagnostics.Stopwatch.GetTimestamp();
                for (var i = 0; i < count; i++) once();
                best = Math.Min(best, (System.Diagnostics.Stopwatch.GetTimestamp() - from) * 1e6 / System.Diagnostics.Stopwatch.Frequency / count);
            }
            return best;
        }
        var read = Best(500, () => PurrInputReader.Read(ref input, 1f));
        Assert.AreEqual(2u, input.mouseButtons);
        var updated = Best(100, () =>
        {
            Buttons(true);
            InputSystem.Update();
            PurrInputReader.Read(ref input, 1f);
        });
        var alone = Best(100, () =>
        {
            Buttons(true);
            InputSystem.Update();
        });
        Debug.Log($"[measured] the devices read: {read:0.00} us; with the Input System's update of all three: {updated:0.00} us, {alone:0.00} us of it with no read");
    }

    [UnityTest]
    public IEnumerator ValuesAndInteractionsAreUnitysOwn()
    {
        yield return Plays();
        Keys(Key.W);
        yield return Until(() => mine.dir == Vector2.up && mine.steer == Vector2.up, "W, by its callback and as read");
        Keys(Key.W, Key.D);
        yield return Until(() => Vector2.Distance(mine.dir, Vector2.one.normalized) < 0.001f, "W and D, as the composite has them");
        Keys();
        yield return Until(() => mine.dir == Vector2.zero && mine.steer == Vector2.zero, "both let go");

        // A Hold of 0.3 s: let go too soon, then held
        InputSystem.QueueStateEvent(mouse, new MouseState().WithButton(MouseButton.Left));
        yield return Frames(0.1f);
        InputSystem.QueueStateEvent(mouse, new MouseState());
        yield return Until(() => mine.fireCanceled == 1, "the short hold's end");
        Assert.AreEqual((1, 0, 0), (mine.fireStarted, mine.firePerformed, mine.fireRead));
        InputSystem.QueueStateEvent(mouse, new MouseState().WithButton(MouseButton.Left));
        yield return Until(() => mine.firePerformed == 1, "the long hold");
        InputSystem.QueueStateEvent(mouse, new MouseState());
        yield return Until(() => mine.fireCanceled == 2, "its end");
        Assert.AreEqual((2, 1, 1), (mine.fireStarted, mine.firePerformed, mine.fireRead));
    }

    [UnityTest]
    public IEnumerator MapsAndBindingsChangeWhileItPlays()
    {
        yield return Plays();
        var controls = InputManager.Instance.Controls;
        IEnumerator Tap(Key key)
        {
            Keys(key);
            yield return Frames(0.15f);
            Keys();
            yield return Frames(0.15f);
        }
        yield return Tap(Key.E);
        Assert.AreEqual((1, 1), (mine.interacted, mine.heard));

        // The manager gives the other map's action, and the first one's rest. A handler taken off hears no more
        controls.Player.Disable();
        controls.Car.Enable();
        yield return Frames(0.15f);
        yield return Tap(Key.E);
        yield return Tap(Key.Space);
        Assert.AreEqual((1, 0), (mine.interacted, mine.jumped));
        yield return Tap(Key.F);
        Assert.AreEqual((2, 1), (mine.interacted, mine.heard));
        controls.Car.Disable();
        controls.Player.Enable();

        controls.Player.Jump.ApplyBindingOverride("<Keyboard>/k");
        yield return Frames(0.15f);
        yield return Tap(Key.K);
        Assert.AreEqual(1, mine.jumped);
        yield return Tap(Key.Space);
        Assert.AreEqual(1, mine.jumped);
    }

    // The docs' pause menu (docs/pages/time-scale.md)
    [UnityTest]
    public IEnumerator EscapePausesTheMatchAndResumesIt()
    {
        yield return Plays();
        var pause = One<MatchPause>();
        var menu = One<PauseMenu>();
        Keys(Key.Escape);
        yield return Until(() => pause.paused && menu.panel.activeSelf, "the pause and its panel");
        Keys();
        yield return Frames(0.2f);

        int ticks = mine.ticks, pressed = mine.pressed, played = mine.played;
        var walked = mine.walked;
        Keys(Key.W, Key.Space);
        yield return Frames(0.4f);
        Keys();
        yield return Frames(0.2f);
        Assert.Greater(mine.ticks, ticks, "a paused match still ticks");
        Assert.AreEqual(walked, mine.walked, "nothing moves by the match's clock");
        Assert.AreEqual((pressed + 1, played), (mine.pressed, mine.played), "a press is still read, and the check of the scale leaves it out");

        menu.Resume();
        yield return Until(() => !pause.paused && !menu.panel.activeSelf, "the match to go on");
        Keys(Key.W, Key.Space);
        yield return Until(() => mine.walked > walked && mine.played == played + 1, "the player to move and act again");
        Keys();
    }

    [UnityTest]
    public IEnumerator ThisPlayersOwnMenuRestsTheirKeysAndTheMatchGoesOn()
    {
        yield return Plays();
        var menu = One<SettingsMenu>();
        Keys(Key.W);
        yield return Until(() => mine.steer == Vector2.up, "W");
        menu.Open();
        yield return Until(() => mine.steer == Vector2.zero && mine.dir == Vector2.zero, "W to read as let go");
        int ticks = mine.ticks, jumped = mine.jumped;
        var walked = mine.walked;
        Keys(Key.W, Key.Space);
        yield return Frames(0.3f);
        Assert.Greater(mine.ticks, ticks);
        Assert.AreEqual((walked, jumped), (mine.walked, mine.jumped));
        menu.Close();
        yield return Until(() => mine.steer == Vector2.up, "W, still held, to be read again");
        Keys();
    }
}
