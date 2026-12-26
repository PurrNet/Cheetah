// (With PurrToolbar, which says when it's there)
#if !UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS
using UnityEditor;
using UnityEngine;
using UnityEngine.UIElements;

namespace PurrNet.Cheetah.Editor
{
    // The main toolbar's second Play button, beside Unity's own: Play with the game optimized (PurrOptimizedPlay).
    // Unity's button in Cheetah's colors, going fast: it fills while the game compiles, and burns for as long as the
    // optimized game plays, so nobody has to remember which Play this is.
    sealed class PurrPlayButton : VisualElement
    {
        internal const string Path = "Cheetah/Play Optimized";
        const int Pattern = 48; // How wide the flowing colors are before they repeat

        static readonly Color yellow = new Color32(255, 209, 64, 255), orange = new Color32(255, 138, 28, 255), red = new Color32(244, 72, 32, 255);
        static Texture2D flowing;

        readonly VisualElement flow, icon;
        readonly IVisualElementScheduledItem ticking;
        PurrOptimizedPlay.Step step = (PurrOptimizedPlay.Step)(-1);
        bool playing, over;

        bool Fast => step == PurrOptimizedPlay.Step.Playing;
        bool Preparing => step == PurrOptimizedPlay.Step.Preparing || step == PurrOptimizedPlay.Step.Starting;

        internal PurrPlayButton()
        {
            name = "PurrPlayOptimized";
            style.width = 36;
            style.height = 20;
            style.marginLeft = style.marginRight = 2;
            style.alignSelf = Align.Center;
            style.flexShrink = 0;
            // (Not clipped: the main toolbar before 6000.3 has no stencil, and draws a rounded clip as a white box)
            style.borderTopLeftRadius = style.borderTopRightRadius = style.borderBottomLeftRadius = style.borderBottomRightRadius = 3;
            flow = new VisualElement { pickingMode = PickingMode.Ignore };
            flow.style.position = Position.Absolute;
            flow.style.borderTopLeftRadius = flow.style.borderBottomLeftRadius = flow.style.borderTopRightRadius = flow.style.borderBottomRightRadius = 3;
            flow.style.left = flow.style.top = flow.style.bottom = 0;
            flow.style.backgroundImage = Flowing();
            flow.style.backgroundRepeat = new BackgroundRepeat(Repeat.Repeat, Repeat.Repeat);
            flow.style.backgroundSize = new BackgroundSize(Pattern, 20);
            icon = new VisualElement { pickingMode = PickingMode.Ignore };
            icon.style.position = Position.Absolute;
            icon.style.left = icon.style.top = icon.style.bottom = icon.style.right = 0;
            icon.generateVisualContent = Draw;
            Add(flow);
            Add(icon);
            this.AddManipulator(new Clickable(Pressed));
            RegisterCallback<PointerEnterEvent>(_ => Over(true));
            RegisterCallback<PointerLeaveEvent>(_ => Over(false));
            // A few frames a second are enough to look alive, and cost a measurement of the game next to nothing
            ticking = schedule.Execute(Tick).Every(66);
            schedule.Execute(Look).Every(100);
            Look();
        }

        void Pressed()
        {
            PurrOptimizedPlay.Press();
            Look();
        }

        void Over(bool now)
        {
            over = now;
            Color();
            Tick();
        }

        // What the button says of now; the rest is drawn again only where that changed
        void Look()
        {
            var now = PurrOptimizedPlay.Now;
            var plays = EditorApplication.isPlaying;
            if (Preparing) flow.style.width = Length.Percent(100 * Mathf.Max(0.08f, PurrOptimizedPlay.Progressed));
            if (now == step && plays == playing) return;
            step = now;
            playing = plays;
            flow.style.display = Fast || Preparing ? DisplayStyle.Flex : DisplayStyle.None;
            if (Fast) flow.style.width = Length.Percent(100);
            SetEnabled(!playing || Fast);
            tooltip = Fast ? "The simulation is running optimized. Press to stop."
                : Preparing ? "Optimizing the game. Play starts when it's done. Press to cancel."
                : playing ? "This Play isn't optimized. Stop it first, then press this to play optimized."
                : "Play Optimized: runs the simulation at full speed, as in a build. Code changes take longer to compile. Your views still run in the editor.";
            Color();
            Tick();
        }

        void Color()
        {
            // Unity's own buttons' background in each skin
            style.backgroundColor = EditorGUIUtility.isProSkin
                ? (UnityEngine.Color)(over ? new Color32(103, 103, 103, 255) : new Color32(77, 77, 77, 255))
                : (UnityEngine.Color)(over ? new Color32(236, 236, 236, 255) : new Color32(223, 223, 223, 255));
            icon.MarkDirtyRepaint();
        }

        void Tick()
        {
            if (!Fast && !Preparing && !(over && enabledSelf))
            {
                ticking.Pause();
                return;
            }
            ticking.Resume();
            var at = (float)(EditorApplication.timeSinceStartup * 40 % Pattern);
            flow.style.backgroundPositionX = new BackgroundPosition(BackgroundPositionKeyword.Left, at);
            icon.MarkDirtyRepaint();
        }

        void Draw(MeshGenerationContext context)
        {
            var painter = context.painter2D;
            var size = icon.contentRect.size;
            var middle = size.y / 2;
            var moving = Fast || Preparing || over && enabledSelf;
            var time = moving ? (float)EditorApplication.timeSinceStartup : 0;
            var lit = Fast || Preparing; // Over the flowing colors
            painter.lineCap = LineCap.Round;
            painter.lineJoin = LineJoin.Round;

            // What it leaves behind: three lines, which stream back as it goes
            for (var i = 0; i < 3; i++)
            {
                var gone = moving ? (time * 2.2f + i * 0.37f) % 1 : i == 1 ? 0.35f : 0.1f;
                var right = 12.5f - gone * 7;
                var color = lit ? UnityEngine.Color.white : UnityEngine.Color.Lerp(orange, red, gone);
                color.a = moving ? 0.95f - gone * 0.8f : 0.75f;
                painter.strokeColor = color;
                painter.lineWidth = 1.5f;
                painter.BeginPath();
                painter.MoveTo(new Vector2(right - 4, middle + (i - 1) * 4));
                painter.LineTo(new Vector2(right, middle + (i - 1) * 4));
                painter.Stroke();
            }

            if (Fast)
            {
                // Unity's Stop
                const float half = 5;
                var at = new Vector2(21, middle);
                painter.fillColor = UnityEngine.Color.white;
                painter.BeginPath();
                painter.MoveTo(at + new Vector2(-half, -half));
                painter.LineTo(at + new Vector2(half, -half));
                painter.LineTo(at + new Vector2(half, half));
                painter.LineTo(at + new Vector2(-half, half));
                painter.ClosePath();
                painter.Fill();
                return;
            }
            var back = 16.5f;
            painter.fillColor = lit ? UnityEngine.Color.white : orange;
            painter.BeginPath();
            painter.MoveTo(new Vector2(back, middle - 5));
            painter.LineTo(new Vector2(back + 9.5f, middle));
            painter.LineTo(new Vector2(back, middle + 5));
            painter.ClosePath();
            painter.Fill();
            if (!lit) painter.strokeGradient = Edge();
            else painter.strokeColor = UnityEngine.Color.white;
            painter.lineWidth = 2;
            painter.Stroke();
        }

        static Gradient edge;

        static Gradient Edge()
        {
            return edge ??= new Gradient
            {
                colorKeys = new[] { new GradientColorKey(yellow, 0), new GradientColorKey(orange, 0.35f), new GradientColorKey(red, 0.7f), new GradientColorKey(yellow, 1) },
                alphaKeys = new[] { new GradientAlphaKey(1, 0), new GradientAlphaKey(1, 1) },
            };
        }

        // Red to orange to yellow and back, leaning forward, so it goes on into itself
        static Texture2D Flowing()
        {
            if (flowing != null) return flowing;
            const int height = 20;
            flowing = new Texture2D(Pattern, height, TextureFormat.RGBA32, false) { hideFlags = HideFlags.HideAndDontSave, wrapMode = TextureWrapMode.Repeat };
            var pixels = new Color32[Pattern * height];
            for (var y = 0; y < height; y++)
            {
                for (var x = 0; x < Pattern; x++)
                {
                    var wave = 0.5f - 0.5f * Mathf.Cos((x - y * 0.6f) / Pattern * 2 * Mathf.PI);
                    pixels[y * Pattern + x] = UnityEngine.Color.Lerp(red, orange, wave * 1.15f);
                }
            }
            flowing.SetPixels32(pixels);
            flowing.Apply(false, true);
            return flowing;
        }
    }
}
#endif
