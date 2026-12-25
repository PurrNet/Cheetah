using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Curves and gradients as the Inspector sets them (Assets/Editor/CurvesSetup.cs makes them, in the Curves scene),
    // evaluated once by the match at a run of times, for CurveTests.cs to hold against Unity's own Evaluate: a smooth
    // curve, one of stepped keys, one of weighted keys, one that loops past its ends and one that goes back and forth;
    // a blended gradient and a fixed one.
    public class Grader : SimulatedIdentity
    {
        public const int Samples = 97;      // The curves' times from -2 to 4 by sixteenths; the gradients' from -0.25 to 1.25 by 64ths
        public AnimationCurve smooth, stepped, weighted, looped, bounced;
        public Gradient blended, steps;
        public List<float> curves = new List<float>();  // Each time's five curves, in that order
        public List<float> colors = new List<float>();  // Each time's two gradients' red, green, blue and alpha
        public int graded;

        [Simulate]
        void Grade()
        {
            if (graded > 0)
                return;
            for (int i = 0; i < Samples; i++)
            {
                float t = -2f + i / 16f;
                curves.Add(smooth.Evaluate(t));
                curves.Add(stepped.Evaluate(t));
                curves.Add(weighted.Evaluate(t));
                curves.Add(looped.Evaluate(t));
                curves.Add(bounced.Evaluate(t));
                float g = (i - 16) / 64f;
                Color a = blended.Evaluate(g);
                Color b = steps.Evaluate(g);
                colors.Add(a.r);
                colors.Add(a.g);
                colors.Add(a.b);
                colors.Add(a.a);
                colors.Add(b.r);
                colors.Add(b.g);
                colors.Add(b.b);
                colors.Add(b.a);
            }
            graded = 1;
        }
    }
}
