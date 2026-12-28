using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A figure of the Swings2D scene (Assets/Editor/SwingsSetup2D.cs), whose arm a PurrAnimator turns with a fist's collider at
    // its end. After the physics it reads where the tick's pose has the fist, and asks what is there, what's a little
    // further out, and what's where the fist is at rest: the collider goes with the bone when only the first is met
    public class Swinger2D : SimulatedIdentity
    {
        public Transform arm, fist;
        public int ticks;
        public int met; // How many ticks the fist's collider was where the pose has the fist,
        public int beyond; // ...was 0.3 further out,
        public int left; // ...and was still at the rest while the arm was over 30 degrees from it
        public int bent; // How many ticks the arm was that far
        public float astray; // How many degrees the arm's turn was ever off its state's time, and Twist's
        public Vector2 fistAt;
        public float turn;

        public float bend; // How many degrees further Twist turns the arm, each tick anew

        PurrAnimator anim;

        void Awake() => anim = GetComponent<PurrAnimator>();

        [Command]
        public void Bend(float by, [Sender] PlayerID sender = default)
        {
            bend = by;
        }

        // Turns the bone, after the animation has: the fist at its end goes along, and its collider
        [Simulate, After(Stages.Animation)]
        void Twist()
        {
            if (bend != 0) arm.localRotation *= Quaternion.Euler(0, 0, bend);
        }

        [Simulate, After(Stages.Physics)]
        void Look()
        {
            ticks += 1;
            fistAt = fist.position;
            turn = arm.localEulerAngles.z;
            Vector2 shoulder = arm.position;
            var side = transform.localScale.x < 0 ? -1f : 1f;
            if (Physics2D.OverlapPoint(fistAt) != null) met += 1;
            if (Physics2D.OverlapPoint(shoulder + (fistAt - shoulder) * 1.3f) != null) beyond += 1;
            if (turn > 30 && turn < 330)
            {
                bent += 1;
                if (Physics2D.OverlapPoint(shoulder + new Vector2(side, 0)) != null) left += 1;
            }
            // Swing turns the arm 90 degrees in a second, round and round; a loop's last sample is on its way back
            var time = anim.GetCurrentAnimatorStateInfo(0).normalizedTime;
            time -= Mathf.Floor(time);
            if (time > 0.05f && time < 0.95f) astray = Mathf.Max(astray, Mathf.Abs(turn - bend - time * 90));
        }
    }
}
