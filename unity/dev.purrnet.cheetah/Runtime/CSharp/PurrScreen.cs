// Unity's side of what the simulation's code asks of the player's camera and screen.
// The lowering
// makes each such expression (`Camera.main.ScreenPointToRay(Input.mousePosition)`) a field of the game's local
// singleton `UnityScreen` and of the player's input, whose `Sample` copies it; the package's generator writes a sampler
// for the assembly that works each out with Unity's camera (ScreenSampling). This runs the samplers every frame before
// the game's, on every machine with a player, with where the pointer is as the runner read it, and writes what they
// say into the singleton. A frame of a game that asks nothing of the screen tests one count.

using System;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    static unsafe class PurrScreen
    {
        static float[] numbers = Array.Empty<float>();
        static byte[] bytes = Array.Empty<byte>();
        static bool again; // An action was pressed again within the frame (ActionSource.Pressed)

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrRunner.Sampled = Sample;
        }

        static void Sample(PurrRunner runner)
        {
            // The player's camera, which every input carries whatever the game reads. With none
            // tagged MainCamera, the last one's is kept
            var cam = Camera.main;
            if (cam != null)
            {
                cam.transform.GetPositionAndRotation(out var place, out var turned);
                runner.PlayerCamera(place, ScreenSampling.Angles(turned), cam);
            }
            var count = ScreenSampling.Count;
            if (count == 0) return;
            runner.Pointing(out var mouse, out var pointer);
            ScreenSampling.mousePosition = mouse;
            ScreenSampling.pointerPosition = pointer;
            runner.Fingers(ScreenSampling.touchPositions, out ScreenSampling.touchCount, out ScreenSampling.primaryTouchPosition);
            var schema = runner.schema;
            for (var i = 0; i < count; i++)
            {
                // A singleton the running build hasn't is another build's (a game built from other scripts)
                var type = schema.TypeIndex(ScreenSampling.SingletonAt(i));
                var laid = schema.Type(type);
                if (laid == null || laid.kind != "struct") continue;
                var n = ScreenSampling.NumbersAt(i);
                if (numbers.Length < n) numbers = new float[n];
                ScreenSampling.SampleAt(i, numbers);
                if (bytes.Length < laid.size) bytes = new byte[laid.size];
                Array.Clear(bytes, 0, (int)laid.size);
                fixed (byte* into = bytes)
                {
                    again = false;
                    Write(schema, laid, into, n, false);
                    if (again)
                    {
                        // The frame before had it pressed too, so it is let go first: a tick would hear one long press
                        Write(schema, laid, into, n, true);
                        runner.WriteLocalSingleton(type, into, laid.size);
                        Write(schema, laid, into, n, false);
                    }
                    runner.WriteLocalSingleton(type, into, laid.size);
                }
            }
        }

        static void Write(PurrSchema schema, PurrSchemaType laid, byte* into, int n, bool letGo)
        {
            var at = 0;
            foreach (var field in laid.fields) at = Write(schema, field, into, 0, at, n, letGo);
        }

        // A field's numbers, from `at` on: a number, a vector's parts, a struct's fields in order (a ray's origin, then
        // its direction). What the sampler gave too few of is zero. (No `Math` here: in this namespace it is the
        // simulation's, PurrNet.Cheetah.Math, whose members are lowered code's and throw outside it.) `letGo` is the write
        // before the frame's own: what was pressed again is up, and no number is said, as [Gather] adds each write's up.
        static int Write(PurrSchema schema, PurrSchemaField field, byte* into, uint offset, int at, int n, bool letGo)
        {
            var place = into + offset + field.offset;
            var parts = field.dim > 1 ? (int)field.dim : 1;
            switch (field.kind)
            {
                case "float":
                    for (var d = 0; d < parts; d++, at++) ((float*)place)[d] = at < n && !letGo ? numbers[at] : 0f;
                    return at;
                case "int":
                    for (var d = 0; d < parts; d++, at++) ((int*)place)[d] = at < n && !letGo ? (int)numbers[at] : 0;
                    return at;
                case "bool":
                    var said = at < n ? numbers[at] : 0f;
                    again |= said == 2f;
                    *place = (byte)(said == 0f || letGo && said == 2f ? 0 : 1);
                    return at + 1;
                case "struct":
                    var laid = schema.Type(field.@ref);
                    if (laid == null) return at;
                    foreach (var part in laid.fields) at = Write(schema, part, into, offset + field.offset, at, n, letGo);
                    return at;
            }
            return at;
        }
    }
}
