// Whether a PurrAnimator's character may be on a screen. One that no camera sees has its bones as the last tick left them
// instead of in every frame (Animated.unseen), and its looks aren't played (PurrLooks). Its own player's always is: a
// camera often sits on its head while the rest of it is hidden.

#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

namespace PurrNet.Cheetah.Unity
{
    sealed class PurrSeen
    {
        internal static bool Screen { get; private set; }
        static readonly List<PurrAnimator> carriers = new List<PurrAnimator>(); // Those a camera is on
        static readonly Plane[] planes = new Plane[6];
        static Camera[] cameras = new Camera[4];
        static int cameraCount, camerasOf = -1;

        readonly PurrAnimator of;
        Renderer[] renderers;
        readonly List<Renderer> switched = new List<Renderer>();
        bool always; // What its clips change may show without its renderers
        bool now;
        int frame = -1, looked;

        internal static void Reset()
        {
            Screen = SystemInfo.graphicsDeviceType != GraphicsDeviceType.Null;
            camerasOf = -1;
            carriers.Clear();
        }

        internal PurrSeen(PurrAnimator of)
        {
            this.of = of;
            Look();
        }

        void Look()
        {
            renderers = of.GetComponentsInChildren<Renderer>(true);
            looked = Time.frameCount;
        }

        // Its clips change these of its looks, and turn those at `switches` on and off
        internal void Shows(bool lights, string[] switches)
        {
            always = lights;
            switched.Clear();
            foreach (var path in switches)
            {
                var on = of.transform.Find(path);
                if (on == null) continue;
                foreach (var part in on.GetComponentsInChildren<Component>(true))
                {
                    if (part is Renderer r) switched.Add(r);
                    else if (!(part is Transform || part is MeshFilter || part == null)) always = true;
                }
            }
            frame = -1;
        }

        internal bool Now(bool mine)
        {
            if (frame == Time.frameCount) return now;
            frame = Time.frameCount;
            return now = PurrRunner.ShowsUnseen || (Screen && (mine || always || Carries() || Visible()));
        }

        bool Visible()
        {
            var tells = false;
            var gone = false;
            foreach (var r in renderers)
            {
                if (r == null) gone = true;
                else if (r.isVisible) return true;
                else tells |= r.enabled;
            }
            // (Another model in the old one's place, or one that's still to come)
            if ((gone || !tells) && Time.frameCount - looked > 30) Look();
            if (!tells) return true;
            foreach (var r in switched)
                if (r != null && !(r.enabled && r.gameObject.activeInHierarchy) && InSight(r)) return true; // It may be what's turned on
            return false;
        }

        static void Cameras()
        {
            if (camerasOf == Time.frameCount) return;
            camerasOf = Time.frameCount;
            if (cameras.Length < Camera.allCamerasCount) cameras = new Camera[Camera.allCamerasCount];
            cameraCount = Camera.GetAllCameras(cameras);
            carriers.Clear();
            for (var i = 0; i < cameraCount; i++)
            {
                var on = cameras[i].GetComponentInParent<PurrAnimator>();
                if (on != null) carriers.Add(on);
            }
        }

        bool Carries()
        {
            Cameras();
            return carriers.Count > 0 && carriers.Contains(of);
        }

        static bool InSight(Renderer r)
        {
            var at = r.transform;
            var size = at.lossyScale;
            var box = r.localBounds;
            var bounds = new Bounds(at.TransformPoint(box.center), Vector3.one * (2 * box.extents.magnitude * Mathf.Max(Mathf.Abs(size.x), Mathf.Abs(size.y), Mathf.Abs(size.z))));
            Cameras();
            for (var i = 0; i < cameraCount; i++)
            {
                GeometryUtility.CalculateFrustumPlanes(cameras[i], planes);
                if (GeometryUtility.TestPlanesAABB(planes, bounds)) return true;
            }
            return false;
        }
    }
}
#endif
