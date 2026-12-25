using UnityEngine;

namespace Identities
{
    // Unity's functions that turn a direction, find a rotation's axis, mix a hue and round to a power of two. The
    // Glider works each out in the match, and a test calls the same code as Unity runs it and compares.
    public static class Bearings
    {
        public const int Ways = 10, Turns = 7;
        public const int Count = Ways * Ways * Turns;

        static Vector3 Way(int i)
        {
            switch (i)
            {
                case 0: return new Vector3(0, 0, 1);
                case 1: return new Vector3(0, 0, -2);
                case 2: return new Vector3(1, 2, 3);
                case 3: return new Vector3(-2, -4, -6);
                case 4: return new Vector3(2, 4, 6.5f);
                case 5: return new Vector3(0, 3, 0);
                case 6: return new Vector3(-0.5f, 0.1f, 0.2f);
                case 7: return new Vector3(0, -1, 0);
                case 8: return new Vector3(0, 0, 0);
                default: return new Vector3(5, 0, 0);
            }
        }

        static float Turn(int i)
        {
            switch (i)
            {
                case 0: return 0;
                case 1: return 0.2f;
                case 2: return 0.75f;
                case 3: return 1;
                case 4: return 1.6f;
                case 5: return 4;
                default: return -0.7f;
            }
        }

        // `kind`: which function. Each gives its answer as a vector.
        public static Vector3 Of(int kind, int i)
        {
            Vector3 a = Way(i % Ways), b = Way(i / Ways % Ways);
            float by = Turn(i / (Ways * Ways));
            if (kind == 0) return Vector3.RotateTowards(a, b, by, 0);
            if (kind == 1) return Vector3.RotateTowards(a, b, by, 0.5f);
            if (kind == 2) return Vector3.Slerp(a, b, by);
            if (kind == 3) return Vector3.SlerpUnclamped(a, b, by);
            if (kind == 4 || kind == 5)
            {
                Vector3.OrthoNormalize(ref a, ref b);
                return kind == 4 ? a : b;
            }
            if (kind == 6)
            {
                Vector3 c = new Vector3(by, 1, -0.3f);
                Vector3.OrthoNormalize(ref a, ref b, ref c);
                return c;
            }
            if (kind == 7 || kind == 8)
            {
                Quaternion turn = Quaternion.Euler(a * (40 * by)) * Quaternion.Euler(b * 25);
                turn.ToAngleAxis(out float angle, out Vector3 axis);
                return kind == 7 ? new Vector3(angle, 0, 0) : axis;
            }
            if (kind == 9)
            {
                Color mixed = Color.HSVToRGB((i % 25 - 2) / 20f, i / 25 % 4 / 3f, i / 100 / 4f);
                return new Vector3(mixed.r, mixed.g, mixed.b);
            }
            if (kind == 10)
            {
                Color mixed = Color.HSVToRGB((i % 25 - 2) / 20f, i / 25 % 4 / 3f, i / 100 / 4f, false);
                return new Vector3(mixed.r, mixed.g, mixed.b);
            }
            if (kind == 11)
            {
                Color.RGBToHSV(new Color(i % 5 / 4f, i / 5 % 5 / 4f, i / 25 % 5 / 4f), out float hue, out float saturation, out float value);
                return new Vector3(hue, saturation, value);
            }
            int size = i - 20;
            return new Vector3(Mathf.NextPowerOfTwo(size), Mathf.ClosestPowerOfTwo(size), Mathf.IsPowerOfTwo(size) ? 1 : 0);
        }
    }
}
