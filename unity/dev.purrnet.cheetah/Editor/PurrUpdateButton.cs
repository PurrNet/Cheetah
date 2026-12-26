// (With PurrToolbar, which says when it's there)
#if !UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS
using UnityEngine;
using UnityEngine.UIElements;

namespace PurrNet.Cheetah.Editor
{
    // The toolbar's Update (PurrUpdate): a black arrow up in a circle, on Cheetah's orange. The circle opens and turns
    // while the update is on its way
    sealed class PurrUpdateButton : VisualElement
    {
        static readonly Color orange = new Color32(255, 154, 13, 255), over = new Color32(255, 183, 77, 255), black = new Color32(20, 20, 20, 255);

        readonly VisualElement icon;
        readonly IVisualElementScheduledItem turning;

        internal PurrUpdateButton()
        {
            name = "PurrUpdate";
            style.width = 24;
            style.height = 20;
            style.marginLeft = 2;
            style.marginRight = 4;
            style.alignSelf = Align.Center;
            style.flexShrink = 0;
            style.borderTopLeftRadius = style.borderTopRightRadius = style.borderBottomLeftRadius = style.borderBottomRightRadius = 3;
            style.backgroundColor = orange;
            icon = new VisualElement { pickingMode = PickingMode.Ignore };
            icon.style.position = Position.Absolute;
            icon.style.left = icon.style.top = icon.style.bottom = icon.style.right = 0;
            icon.generateVisualContent = Draw;
            Add(icon);
            this.AddManipulator(new Clickable(PurrUpdate.Press));
            RegisterCallback<PointerEnterEvent>(_ => style.backgroundColor = over);
            RegisterCallback<PointerLeaveEvent>(_ => style.backgroundColor = orange);
            turning = schedule.Execute(icon.MarkDirtyRepaint).Every(33);
            turning.Pause();
        }

        internal void Look()
        {
            tooltip = PurrUpdate.Updating ? $"Updating PurrNet Cheetah to {PurrUpdate.Newer}…" : $"PurrNet Cheetah {PurrUpdate.Newer} is out. You have {PurrUpdate.Current}. Click to update.";
            if (PurrUpdate.Updating) turning.Resume();
            else turning.Pause();
        }

        void Draw(MeshGenerationContext context)
        {
            var painter = context.painter2D;
            var middle = icon.contentRect.size / 2;
            painter.strokeColor = black;
            painter.lineCap = LineCap.Round;
            painter.lineJoin = LineJoin.Round;
            painter.lineWidth = 1.6f;
            var from = PurrUpdate.Updating ? (float)(UnityEditor.EditorApplication.timeSinceStartup * 300 % 360) : 0;
            painter.BeginPath();
            painter.Arc(middle, 6.5f, from, from + (PurrUpdate.Updating ? 270 : 360));
            painter.Stroke();

            painter.lineWidth = 1.7f;
            painter.BeginPath();
            painter.MoveTo(middle + new Vector2(0, 3.4f));
            painter.LineTo(middle + new Vector2(0, -3.2f));
            painter.MoveTo(middle + new Vector2(-2.8f, -0.5f));
            painter.LineTo(middle + new Vector2(0, -3.3f));
            painter.LineTo(middle + new Vector2(2.8f, -0.5f));
            painter.Stroke();
        }
    }
}
#endif
