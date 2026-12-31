// A car that drives by its pedals: beside the PurrRigidbody of an object with PurrWheelColliders, simulated code sets
// `throttle`, `steer`, `brake` and `handbrake`, and the match works out what each wheel is driven, braked and steered by
// (the Box3D package's Car, which purr unity bakes from this component's fields: compiler/cli/unity_assets.c). Simulated
// code reaches it as `GetComponent<PurrCar>()` or through a field the Inspector fills, lowered to that component
// (compiler/csharp/Lowering/Lowerer.Unity.Physics.Cars.cs). Plain C# reads the match's car through it as the frame has
// it; what it writes while the match has the car changes nothing of the match and is said once a member, and outside a
// match sets what the Inspector shows.
//
// purr finds it by its script's GUID (this file's .meta: PURR_CAR_GUID in compiler/cli/unity_assets.h), and reads its
// fields by the names here.

#if PURR_UNITY_PHYSICS && PURR_UNITY_VEHICLES
using System;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Which wheels a <see cref="PurrCar"/>'s throttle drives.</summary>
    public enum CarDrive
    {
        /// <summary>The rear wheels.</summary>
        Rear,

        /// <summary>The front wheels.</summary>
        Front,

        /// <summary>All the wheels.</summary>
        All,
    }

    /// <summary>Drives a car by its pedals. Put it on the PurrRigidbody that has the PurrWheelColliders under it.</summary>
    [DisallowMultipleComponent]
    [RequireComponent(typeof(PurrRigidbody))]
    [AddComponentMenu("PurrNet Cheetah/Purr Car")]
    public sealed class PurrCar : MonoBehaviour
    {
        [Tooltip("Which wheels the throttle drives.")]
        [SerializeField] CarDrive m_Drive = CarDrive.Rear;
        [Tooltip("The fastest it drives forward, in meters per second.")]
        [SerializeField, Min(0)] float m_TopSpeed = 40f;
        [Tooltip("The fastest it drives backward, in meters per second.")]
        [SerializeField, Min(0)] float m_ReverseSpeed = 10f;
        [Tooltip("How fast it gains speed at full throttle, in meters per second each second.")]
        [SerializeField, Min(0)] float m_Acceleration = 6f;
        [Tooltip("How fast it loses speed at full brakes, in meters per second each second.")]
        [SerializeField, Min(0)] float m_BrakeForce = 9f;
        [Tooltip("How far the front wheels turn when it stands still, in degrees.")]
        [SerializeField, Range(0, 80)] float m_SteerAngle = 35f;
        [Tooltip("How far the front wheels turn at top speed, in degrees.")]
        [SerializeField, Range(0, 80)] float m_SteerAngleAtTopSpeed = 8f;
        [Tooltip("How fast the front wheels turn, in degrees per second.")]
        [SerializeField, Min(0)] float m_SteerSpeed = 120f;
        [Tooltip("How much the car resists leaning in a turn. 0 is springs alone.")]
        [SerializeField, Min(0)] float m_AntiRoll = 0.5f;
        [Tooltip("How hard the air presses it down at top speed. 1 is its own weight.")]
        [SerializeField, Min(0)] float m_Downforce = 0.3f;

        // What this machine last read of the match's
        [NonSerialized] bool matched;
        [NonSerialized] int matchAt;
        [NonSerialized] IdentityCar match;

        // Whether this object shows a car of the running game's, which `match` then is, kept as a wheel's is
        bool Shown
        {
            get
            {
                var host = IdentityHost.Current;
                if (host == null) return false;
                if (matchAt == 0 || matchAt != host.WheelsAt)
                {
                    matchAt = host.WheelsAt;
                    matched = host.Car(this, out match);
                }
                return matched;
            }
        }

        void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, "PurrCar", member, ref field, value);
        void Kept(string member) => PurrKept.Kept(this, "PurrCar", member, false);

        /// <summary>How far the gas is pressed: 1 is full speed ahead, below zero drives backward. Against its way, it brakes first.</summary>
        public float throttle { get => Shown ? match.Throttle : 0; set => Kept("throttle"); }
        /// <summary>How far the wheel is turned: 1 is all the way right, -1 all the way left.</summary>
        public float steer { get => Shown ? match.Steer : 0; set => Kept("steer"); }
        /// <summary>How far the brakes are pressed, 0 to 1.</summary>
        public float brake { get => Shown ? match.Brake : 0; set => Kept("brake"); }
        /// <summary>Whether the handbrake is pulled. It locks the rear wheels, so the car slides.</summary>
        public bool handbrake { get => Shown && match.Handbrake; set => Kept("handbrake"); }

        /// <summary>How fast it drives forward, in meters per second. Below zero it drives backward.</summary>
        public float speed => Shown ? match.Speed : 0;

        /// <summary>Which wheels the throttle drives.</summary>
        public CarDrive drive { get => Shown ? match.Drive : m_Drive; set => Set(ref m_Drive, value, "drive"); }
        /// <summary>The fastest it drives forward, in meters per second.</summary>
        public float topSpeed { get => Shown ? match.TopSpeed : m_TopSpeed; set => Set(ref m_TopSpeed, value, "topSpeed"); }
        /// <summary>The fastest it drives backward, in meters per second.</summary>
        public float reverseSpeed { get => Shown ? match.ReverseSpeed : m_ReverseSpeed; set => Set(ref m_ReverseSpeed, value, "reverseSpeed"); }
        /// <summary>How fast it gains speed at full throttle, in meters per second each second.</summary>
        public float acceleration { get => Shown ? match.Acceleration : m_Acceleration; set => Set(ref m_Acceleration, value, "acceleration"); }
        /// <summary>How fast it loses speed at full brakes, in meters per second each second.</summary>
        public float brakeForce { get => Shown ? match.BrakeForce : m_BrakeForce; set => Set(ref m_BrakeForce, value, "brakeForce"); }
        /// <summary>How far the front wheels turn when it stands still, in degrees.</summary>
        public float steerAngle { get => Shown ? match.SteerAngle : m_SteerAngle; set => Set(ref m_SteerAngle, value, "steerAngle"); }
        /// <summary>How far the front wheels turn at top speed, in degrees.</summary>
        public float steerAngleAtTopSpeed { get => Shown ? match.SteerAngleAtTopSpeed : m_SteerAngleAtTopSpeed; set => Set(ref m_SteerAngleAtTopSpeed, value, "steerAngleAtTopSpeed"); }
        /// <summary>How fast the front wheels turn, in degrees per second.</summary>
        public float steerSpeed { get => Shown ? match.SteerSpeed : m_SteerSpeed; set => Set(ref m_SteerSpeed, value, "steerSpeed"); }
        /// <summary>How much the car resists leaning in a turn. 0 is springs alone.</summary>
        public float antiRoll { get => Shown ? match.AntiRoll : m_AntiRoll; set => Set(ref m_AntiRoll, value, "antiRoll"); }
        /// <summary>How hard the air presses it down at top speed. 1 is its own weight.</summary>
        public float downforce { get => Shown ? match.Downforce : m_Downforce; set => Set(ref m_Downforce, value, "downforce"); }
    }

    // What the match has of a car, as plain C# reads it through its PurrCar (IdentityHost.Car): the Box3D package's Car as
    // the frame has it
    internal struct IdentityCar
    {
        internal float Throttle, Steer, Brake, Speed;
        internal bool Handbrake;
        internal float TopSpeed, ReverseSpeed, Acceleration, BrakeForce, SteerAngle, SteerAngleAtTopSpeed, SteerSpeed, AntiRoll, Downforce;
        internal CarDrive Drive;
    }

    internal abstract partial class IdentityHost
    {
        // The match's car of the object `of` (a PurrCar) is on, where that object shows an entity that has one
        internal virtual bool Car(Component of, out IdentityCar car)
        {
            car = default;
            return false;
        }
    }

    public static partial class Identities
    {
        /// <summary>
        /// This car as it was at the start of the tick: <c>speed = target.Previous().speed;</c>. Reading it doesn't wait
        /// for the methods of the tick that change the car, and it can't be changed.
        /// </summary>
        public static PurrCar Previous(this PurrCar car) => throw PlainCSharp.Simulated("PurrCar.Previous");
    }
}
#endif
