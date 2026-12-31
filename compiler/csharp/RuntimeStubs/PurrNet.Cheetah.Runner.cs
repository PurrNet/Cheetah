// The package's runner, as plain C# names it (a menu, a test): stand-ins of unity/dev.purrnet.cheetah/Runtime's
// PurrRunner, PurrEmbedInput and PurrTravel with their signatures, as far as the developer pages use them, so that
// their examples compile outside Unity (`node tools/docs.mjs --check-unity`). Nothing here plays a match.

namespace PurrNet.Cheetah.Unity
{
    // purr_embed_travel_state: what time travel is doing (PurrRunner.travel)
    public enum PurrTravelState : uint { Off = 0, None = 1, Live = 2, Paused = 3, Replay = 4 }

    public enum PurrTimeTravel { Off, Editor, EditorAndPlayers }

    public enum PurrLateJoiners { ProjectDefault, Checked, AlwaysChecked, NeverChecked }

    public struct PurrEmbedStatus
    {
        public uint state, verifiedTick;
        public byte server;
    }

    // Where time travel is. Tick n is the world after n ticks.
    public struct PurrTravel
    {
        public PurrTravelState state;
        public uint first, kept, last, shown, tickRate;
        public uint checkedTo, differs, unreadable;
        public byte playing, otherBuild, background, followed;
        public ulong hash, expected, got;
        public uint fieldsReset, entitiesDropped, tasksDropped;
        public string why => "";
        public string refused => "";
    }

    // This machine's input for a frame, which a test or a bot adds to
    public struct PurrEmbedInput
    {
        public const int TextMax = 32;
        public const int TouchMax = 32;
        public float mouseX, mouseY, wheelX, wheelY, movedX, movedY;
        public uint mouseButtons;
        public byte mouseLocked, gamepad, touchscreen;
        public float leftX, leftY, rightX, rightY, leftTrigger, rightTrigger;
        public uint gamepadButtons;

        public bool Hold(string key, bool held = true) => key != null;
    }

    // The names `Hold` takes
    public static class PurrInputReader
    {
        public static readonly string[] Keys = { "a", "space", "enter" };
    }

    public sealed class PurrRunner : UnityEngine.MonoBehaviour
    {
        public static PurrRunner current { get; private set; }

        public delegate void InputEdit(ref PurrEmbedInput input);
        public event InputEdit editInput;

        public bool SetInput<T>(T input) where T : struct => true;
        public bool Set<T>(T value) => true;

        public PurrEmbedStatus status => default;
        public PurrTimeTravel timeTravel = PurrTimeTravel.Editor;
        public float correctionSmoothing = 1f;
        public bool separateThread;
        public PurrLateJoiners lateJoiners { get; set; }
        public int lateJoinLimit { get; set; } = 20;
        public float joinProgress => 0f;
        public int timeout { get; set; }
        public void KeepTicks() { }
        public bool running => false;
        public string room => "";
        public string roomRegion => "";
        public int ping => 0;
        public string message => "";

        public void SetDesyncCheck(bool on) { }

        public byte[] SaveCheckpoint() => null;
        public byte[] SaveCheckpoint(out string said) { said = ""; return null; }
        public bool LoadCheckpoint(byte[] bytes) => false;
        public bool LoadCheckpoint(byte[] bytes, out string said) { said = ""; return false; }

        public PurrTravel travel => default;
        public bool Pause() => false;
        public bool Resume() => false;
        public bool ShowTick(uint tick) => false;
        public byte[] Recording() => null;
        public bool Replay(byte[] recording) => false;
        public bool ReplayFile(string path) => false;
        public void EndReplay() { }

        // C#'s compiler says nothing of an event or a setter no code of its own uses
        void Raise()
        {
            var input = default(PurrEmbedInput);
            editInput?.Invoke(ref input);
            current = this;
        }
    }
}
