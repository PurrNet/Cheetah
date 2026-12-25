// What the runner offers Unity's side of what the simulation's code asks of the player's camera and screen
// (Runtime/CSharp/PurrScreen.cs, which knows the API the generated samplers are written against and this assembly
// doesn't): a moment of the frame, where the pointer is this frame, and a local singleton written whole. In a file of
// its own: the runner's own file has one call of it, in Frame.

using System;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        // Each frame, once the devices are read and the game's own edits made (EditInput), before the game's frame
        // and what plain C# wrote is written: where what the code asks of the camera and the screen is worked out and
        // kept in the game's local singleton, which the input's Sample reads
        internal static Action<PurrRunner> Sampled;

        // This machine's camera, as Unity has it: its place, its pitch, yaw and roll, and its lens, both kinds' numbers of it
        internal void PlayerCamera(Vector3 place, Vector3 turned, Camera cam)
        {
            library.PlayerCamera(embed, place.x, place.y, place.z, turned.x, turned.y, turned.z, cam.fieldOfView, cam.aspect,
                cam.nearClipPlane, cam.farClipPlane, cam.orthographicSize, (byte)(cam.orthographic ? 1 : 0));
        }

        // Where the pointer is this frame, as the game's frame is handed it, in Unity's screen places (pixels from the
        // bottom left; the devices' are from the top left, PurrInputReader): the mouse, and the pointer, which is the
        // first touch where a finger is down and the mouse elsewhere
        internal void Pointing(out Vector2 mouse, out Vector2 pointer)
        {
            float height = Screen.height;
            mouse = new Vector2(input.mouseX, height - input.mouseY);
            pointer = mouse;
            if (input.touchCount == 0) return;
            fixed (byte* touches = input.touches)
            {
                var first = (PurrEmbedTouch*)touches;
                pointer = new Vector2(first->x, height - first->y);
            }
        }

        // The fingers on the screen this frame, the first to touch first, from the touch events the game's frame is handed
        // (`Input.GetTouch(n).position` asked of the camera): each kept by the
        // system's number for it while it touches, a finger that lifted kept for the frame it lifted in, as the
        // simulation's touch screen counts it in that tick. The primary touch is the one that touched while none was;
        // its place stays where it lifted. In Unity's screen places, as Pointing's.
        struct Finger
        {
            public uint Source;
            public Vector2 At;
            public bool Lifted;
        }

        readonly Finger[] fingers = new Finger[10];
        int fingerCount;
        bool primaryHeld;
        uint primarySource;
        Vector2 primaryAt;

        internal void Fingers(Vector2[] into, out int count, out Vector2 primary)
        {
            var kept = 0;
            for (var i = 0; i < fingerCount; i++)
            {
                if (!fingers[i].Lifted) fingers[kept++] = fingers[i];
            }
            fingerCount = kept;
            float height = Screen.height;
            fixed (byte* touches = input.touches)
            {
                var events = (PurrEmbedTouch*)touches;
                for (var e = 0; e < input.touchCount; e++)
                {
                    var touch = events[e];
                    var at = new Vector2(touch.x, height - touch.y);
                    var i = 0;
                    while (i < fingerCount && (fingers[i].Source != touch.source || fingers[i].Lifted)) i++;
                    if (touch.phase == 0)
                    {
                        if (i == fingerCount && fingerCount < fingers.Length) fingers[fingerCount++] = new Finger { Source = touch.source, At = at };
                        if (!primaryHeld)
                        {
                            primaryHeld = true;
                            primarySource = touch.source;
                        }
                    }
                    else if (i < fingerCount)
                    {
                        fingers[i].At = at;
                        fingers[i].Lifted = touch.phase >= 2;
                    }
                    if (primaryHeld && touch.source == primarySource)
                    {
                        primaryAt = at;
                        if (touch.phase >= 2) primaryHeld = false;
                    }
                }
            }
            count = fingerCount < into.Length ? fingerCount : into.Length;
            for (var i = 0; i < count; i++) into[i] = fingers[i].At;
            primary = primaryAt;
        }

        // A local singleton's value written whole, its bytes laid out as the schema says: false where the game took
        // none of it. The packet in hand is not marked to be written again (`written`, as a script's Set marks it):
        // nothing reads the screen's singleton from the packet (the simulation reads it from the input, the views from
        // the match), and the mark made every frame's first read of local state (LocalFresh, Ask) read the whole
        // packet again, ten thousand rows of it where a game had them, and grow what that read keeps
        // (ShownTests.TenThousandObjectsLinesAreMeasuredAndMakeNothing counted it: 1 to 3 managed allocations)
        internal bool WriteLocalSingleton(int type, byte* bytes, uint size)
        {
            return library.LocalValue(embed, (uint)type, 0, 0, bytes, size) != 0;
        }
    }
}
