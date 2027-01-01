// The match's animator on screen and to plain C#: each frame, every object with a PurrAnimator whose entity the match
// has gets its bones' local Transforms set to the pose this machine worked out of what the match plays (the Animator
// package's view Shown: Animated's local `pose`, each bone's LocalPose); and plain C#'s reads of the PurrAnimator
// (GetFloat, GetCurrentAnimatorStateInfo...) are answered from the same row. No blending is done here: the pose is
// the package's, so what is shown is what the match's code reads, a rollback included. Unity's own Animator on such
// an object is turned off, but where its clips change what the match doesn't have: it plays that (PurrLooks).

#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        sealed partial class Host
        {
            internal override bool Animated(Component of, IdentityAnimated into) => PurrAnimatorsShown.Read(Runner, of, into);
        }
    }

    static unsafe class PurrAnimatorsShown
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrRunner.AnimatorsPlaced = Place;
            PurrRunner.AnimatorsAwake = Awake;
            PurrRunner.AfterViews = Late;
            PurrAnimator.OnDisabled = ReleaseBones;
            PurrAnimator.OnGone = a => (a.Shows as PurrLooks)?.Remove(false);
            PurrSeen.Reset();
            PurrLooks.Reset();
            looksMap = null;
            laid = null;
            aimedEntities = Array.Empty<PurrEntityId>();
            aimedAnimators = Array.Empty<PurrAnimator>();
        }

        static void ReleaseBones(PurrAnimator a)
        {
            if (a.BoneEntities is PurrEntity[] entities)
            {
                for (var i = 0; i < entities.Length; i++)
                {
                    if (entities[i] != null) entities[i].Posed = false;
                }
                a.BoneEntities = null;
            }
            a.Bones = null;
            a.BonesOf = null;
        }

        // Where the running game's Animator.Animated has what is read, found by name once a schema: none (type -1) in a
        // game without the package, or with an Animated laid out otherwise
        sealed class Laid
        {
            internal PurrSchema Schema;
            internal int Type = -1, Local = -1;
            internal int Speed, ApplyRootMotion, RootPosition, RootRotation, Values, Weights;
            internal int Pose, PoseSize, PosePosition, PoseRotation, PoseScale;
            internal int ShownController, ShownControllerSize;
            internal int States, StateSize, StateIndex, StateFull, StateShort, StateTag, StateTime, StateLength, StateSpeed, StateMultiplier, StateLoop;
            internal int Transitions, TransitionSize, TransitionNameHash, TransitionTime, TransitionDuration, TransitionAny;
            internal int ParameterHashes, LayerNames, LayerNameSize, BoneNames, BoneNameSize;
            internal int Keys, KeySize, KeyHash, KeyPath, KeyLayer;
            // This machine's goals (Animated.viewIK), which the frame's plain C# sets: -1 where they aren't laid out
            // as the package's IK, IKGoal and LookAt are
            internal int ViewIK = -1, ViewIKSize, Goals, GoalSize, GoalBone, GoalPosition, GoalPositionWeight, GoalRotation, GoalRotationWeight, GoalHint, GoalHintWeight;
            internal int Look, LookPosition, LookWeight, LookBody, LookHead, LookEyes, LookClamp, LookHeadBone;
            internal int Clips = -1, ClipSize, ShownHash, ClipHash, ClipLayer, ClipGroup, ClipWeight, ClipTime; // Those it plays, -1 likewise
            internal int Unseen = -1; // What it's told of one that no camera sees, likewise
        }

        static Laid laid;

        static Laid Lay(PurrRunner runner)
        {
            var schema = runner.schema;
            if (schema == null) return null;
            if (laid != null && laid.Schema == schema) return laid.Type >= 0 ? laid : null;
            laid = new Laid { Schema = schema };
            var l = laid;
            var index = schema.TypeIndex("Animator.Animated");
            var t = schema.Type(index);
            if (t == null || (uint)t.local >= (uint)schema.types.Length) return null;
            var local = schema.types[t.local];
            bool Plain(PurrSchemaType of, string name, string type, uint size, out int offset)
            {
                var f = of?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.type == type && f.size == size && f.offset + size <= of.size;
            }
            // A list field, its element's type and size
            bool Listed(PurrSchemaType of, string name, out int offset, out int size, out PurrSchemaType element)
            {
                var f = of?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                size = f != null ? (int)f.element : 0;
                element = f != null && (uint)f.@ref < (uint)schema.types.Length ? schema.types[f.@ref] : null;
                return f != null && f.kind == "list" && f.element > 0 && f.offset + 4 <= of.size;
            }
            bool Texts(PurrSchemaType of, string name, out int offset, out int size)
            {
                var f = of?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                size = f != null ? (int)f.element : 0;
                return f != null && f.kind == "list" && f.element >= 4 && f.offset + 4 <= of.size;
            }
            if (!Plain(t, "speed", "float", 4, out l.Speed) || !Plain(t, "applyRootMotion", "bool", 1, out l.ApplyRootMotion)
                || !Plain(t, "rootPosition", "float3", 12, out l.RootPosition) || !Plain(t, "rootRotation", "quaternion", 16, out l.RootRotation)
                || !Listed(t, "values", out l.Values, out var floatSize, out _) || floatSize != 4
                || !Listed(t, "weights", out l.Weights, out floatSize, out _) || floatSize != 4)
                return null;
            if (!Listed(local, "pose", out l.Pose, out l.PoseSize, out var pose)
                || !Plain(pose, "position", "float3", 12, out l.PosePosition) || !Plain(pose, "rotation", "quaternion", 16, out l.PoseRotation)
                || !Plain(pose, "scale", "float3", 12, out l.PoseScale))
                return null;
            var controller = local.Field("shownController");
            if (controller == null || controller.kind == "list" || controller.kind == "text" || (controller.size != 1 && controller.size != 2 && controller.size != 4)) return null;
            l.ShownController = (int)controller.offset;
            l.ShownControllerSize = (int)controller.size;
            if (!Listed(local, "shownStates", out l.States, out l.StateSize, out var state)
                || !Plain(state, "state", "int", 4, out l.StateIndex) || !Plain(state, "fullPathHash", "int", 4, out l.StateFull)
                || !Plain(state, "shortNameHash", "int", 4, out l.StateShort) || !Plain(state, "tagHash", "int", 4, out l.StateTag)
                || !Plain(state, "normalizedTime", "float", 4, out l.StateTime) || !Plain(state, "length", "float", 4, out l.StateLength)
                || !Plain(state, "speed", "float", 4, out l.StateSpeed) || !Plain(state, "speedMultiplier", "float", 4, out l.StateMultiplier)
                || !Plain(state, "loop", "bool", 1, out l.StateLoop))
                return null;
            if (!Listed(local, "shownTransitions", out l.Transitions, out l.TransitionSize, out var transition)
                || !Plain(transition, "nameHash", "int", 4, out l.TransitionNameHash) || !Plain(transition, "normalizedTime", "float", 4, out l.TransitionTime)
                || !Plain(transition, "duration", "float", 4, out l.TransitionDuration) || !Plain(transition, "anyState", "bool", 1, out l.TransitionAny))
                return null;
            if (!Listed(local, "parameterHashes", out l.ParameterHashes, out var intSize, out _) || intSize != 4
                || !Texts(local, "layerNames", out l.LayerNames, out l.LayerNameSize) || !Texts(local, "boneNames", out l.BoneNames, out l.BoneNameSize))
                return null;
            if (!Listed(local, "states", out l.Keys, out l.KeySize, out var key) || !Plain(key, "hash", "int", 4, out l.KeyHash)
                || !Plain(key, "pathHash", "int", 4, out l.KeyPath) || !Plain(key, "layer", "int", 4, out l.KeyLayer))
                return null;
            l.Type = index;
            l.Local = t.local;
            if (Plain(local, "shownHash", "int", 4, out l.ShownHash) && Listed(local, "shownClips", out var clips, out l.ClipSize, out var clip)
                && Plain(clip, "hash", "int", 4, out l.ClipHash) && Plain(clip, "layer", "int", 4, out l.ClipLayer)
                && Plain(clip, "group", "int", 4, out l.ClipGroup) && Plain(clip, "weight", "float", 4, out l.ClipWeight)
                && Plain(clip, "time", "float", 4, out l.ClipTime))
                l.Clips = clips;
            if (Plain(local, "unseen", "bool", 1, out var unseen)) l.Unseen = unseen;
            // The goals, where the package lays them out as this reads them: none taken otherwise, the pose shown still
            var ik = local.Field("viewIK");
            var laidIK = ik != null && ik.kind == "struct" ? schema.Type(ik.@ref) : null;
            var look = laidIK?.Field("look");
            var laidLook = look != null && look.kind == "struct" ? schema.Type(look.@ref) : null;
            if (laidIK != null && laidLook != null
                && Listed(laidIK, "goals", out l.Goals, out l.GoalSize, out var goal)
                && Plain(goal, "bone", "int", 4, out l.GoalBone) && Plain(goal, "position", "float3", 12, out l.GoalPosition)
                && Plain(goal, "positionWeight", "float", 4, out l.GoalPositionWeight) && Plain(goal, "rotation", "quaternion", 16, out l.GoalRotation)
                && Plain(goal, "rotationWeight", "float", 4, out l.GoalRotationWeight) && Plain(goal, "hint", "float3", 12, out l.GoalHint)
                && Plain(goal, "hintWeight", "float", 4, out l.GoalHintWeight)
                && Plain(laidLook, "position", "float3", 12, out l.LookPosition) && Plain(laidLook, "weight", "float", 4, out l.LookWeight)
                && Plain(laidLook, "bodyWeight", "float", 4, out l.LookBody) && Plain(laidLook, "headWeight", "float", 4, out l.LookHead)
                && Plain(laidLook, "eyesWeight", "float", 4, out l.LookEyes) && Plain(laidLook, "clampWeight", "float", 4, out l.LookClamp)
                && Plain(laidLook, "head", "int", 4, out l.LookHeadBone)
                && ik.offset + laidIK.size <= local.size && look.offset + laidLook.size <= laidIK.size)
            {
                l.ViewIK = (int)ik.offset;
                l.ViewIKSize = (int)laidIK.size;
                l.Look = (int)look.offset;
            }
            return l;
        }

        // The PurrEntity on a PurrAnimator's object, kept once found: looked for again until then, as the runner adds it
        // to a scene's object when the match first shows its entity, frames after the PurrAnimator was enabled
        static PurrEntity EntityOf(PurrAnimator a)
        {
            if (a.Entity == null) a.Entity = a.TryGetComponent<PurrEntity>(out var e) ? e : null;
            return a.Entity as PurrEntity;
        }

        static int Controller(byte* local, Laid l)
        {
            var at = local + l.ShownController;
            return l.ShownControllerSize == 1 ? at[0] : l.ShownControllerSize == 2 ? *(ushort*)at : *(int*)at;
        }

        /// <summary>How many bones the last frame set, of how many PurrAnimators: what a frame's pose cost is measured by.</summary>
        internal static int BonesSet, AnimatorsSet;

        // Each frame: the bones of every PurrAnimator whose object shows an entity of this runner's, in the pose its
        // row's `pose` has
        static void Place(PurrRunner runner)
        {
            BonesSet = AnimatorsSet = 0;
            var all = PurrAnimator.Enabled;
            if (all.Count == 0) return;
            var l = Lay(runner);
            if (l == null) return;
            // Asked once before any row is read: asking may write the packet again, which moves its rows
            var first = -1;
            for (var i = 0; i < all.Count && first < 0; i++)
            {
                var v = EntityOf(all[i]);
                if (v != null && v.runner == runner && v.Row >= 0) first = v.Row;
            }
            if (first < 0) return;
            runner.RowOf(l.Local, first);
            for (var i = 0; i < all.Count; i++)
            {
                var count = Pose(runner, l, all[i]);
                if (count < 0) continue;
                BonesSet += count;
                AnimatorsSet++;
            }
            // Those that come into sight or leave it, from the next frame on (this one's rows are read)
            for (var i = 0; l.Unseen >= 0 && i < all.Count; i++)
            {
                var a = all[i];
                var v = EntityOf(a);
                if (v == null || v.runner != runner || v.Row < 0 || a.Bones == null) continue;
                var id = v.entity.id;
                var seen = Seen(a, v);
                if (seen != a.Unseen && a.UnseenOf == (id.birth, id.lineage)) continue;
                var to = runner.LocalFieldBegin(1);
                if (to == null) continue;
                *to = (byte)(seen ? 0 : 1);
                if (!runner.LocalFieldSend(l.Local, l.Unseen, id.birth, id.lineage, markWritten: false)) continue;
                a.Unseen = !seen;
                a.UnseenOf = (id.birth, id.lineage);
            }
        }

        static bool Seen(PurrAnimator a, PurrEntity view)
        {
            if (!(a.Sight is PurrSeen sight)) a.Sight = sight = new PurrSeen(a);
            return sight.Now(view.entity.mine);
        }

        // Once those made or turned on this frame are awake: their bones, which Place had none of, and what every one's clips
        // change beside the bones
        static void Awake(PurrRunner runner)
        {
            var woken = PurrAnimator.Woken;
            var looks = PurrLooks.Plays && runner.map.looks.Length > 0;
            if (woken.Count == 0 && !looks) return;
            var l = Lay(runner);
            var all = PurrAnimator.Enabled;
            var first = -1;
            for (var i = 0; l != null && i < all.Count && first < 0; i++)
            {
                var v = EntityOf(all[i]);
                if (v != null && v.runner == runner && v.Row >= 0) first = v.Row;
            }
            if (first >= 0) runner.RowOf(l.Local, first); // (may write the packet again)
            for (var i = 0; first >= 0 && i < woken.Count; i++) Pose(runner, l, woken[i]);
            woken.Clear();
            PurrLooks.Shown = PurrLooks.Joined = 0;
            if (!looks || first < 0 || l.Clips < 0) return;
            for (var i = 0; i < all.Count; i++) Looks(runner, l, all[i]);
            if (PurrLooks.Shown > 0) PurrLooks.Evaluate(runner);
        }

        static PurrUnityMap looksMap; // The map looksOf is of
        static readonly Dictionary<int, PurrLookClips> looksOf = new Dictionary<int, PurrLookClips>();

        static PurrLookClips LooksOf(PurrRunner runner, int hash)
        {
            var map = runner.map;
            if (!ReferenceEquals(map, looksMap))
            {
                looksMap = map;
                looksOf.Clear();
            }
            if (looksOf.TryGetValue(hash, out var clips)) return clips;
            foreach (var one in map.looks)
            {
                if (one.hash == hash) clips = PurrBuilt.LooksOf(one);
            }
            return looksOf[hash] = clips;
        }

        static void Looks(PurrRunner runner, Laid l, PurrAnimator a)
        {
            var view = EntityOf(a);
            if (view == null || view.runner != runner || view.Row < 0) return;
            var plays = a.Shows as PurrLooks;
            var row = runner.RowOf(l.Local, view.Row);
            if (row < 0) return;
            var local = runner.packet.Row((uint)l.Local, row, out _, true);
            if (local == null) return;
            var clips = LooksOf(runner, *(int*)(local + l.ShownHash));
            if (plays?.Of.Of != clips)
            {
                plays?.Remove(true);
                a.Shows = plays = clips != null ? new PurrLooks(runner, a, clips) : null;
                Seen(a, view);
                ((PurrSeen)a.Sight).Shows(clips != null && clips.always, clips?.switches ?? Array.Empty<string>());
            }
            if (plays == null || !plays.Seen(Seen(a, view))) return;
            var told = runner.packet.List(*(uint*)(local + l.Clips), (uint)l.ClipSize, out var count);
            if (PurrLooks.Row.Length < count) PurrLooks.Row = new PurrLooks.Told[count * 2];
            var kept = 0;
            for (var i = 0; i < count; i++)
            {
                var clip = told + (long)i * l.ClipSize;
                var layer = *(int*)(clip + l.ClipLayer);
                var at = plays.Of.Find(layer, *(int*)(clip + l.ClipHash));
                if (at < 0 || (uint)layer >= (uint)clips.additive.Length) continue; // (of a build whose map isn't here yet)
                PurrLooks.Row[kept++] = new PurrLooks.Told { Clip = at, Layer = layer, Group = *(int*)(clip + l.ClipGroup),
                    Weight = *(float*)(clip + l.ClipWeight), Time = *(float*)(clip + l.ClipTime) };
            }
            plays.Show(kept);
        }

        // An object's bones set to the pose its row's `pose` has in the packet in hand: how many, -1 for none
        static int Pose(PurrRunner runner, Laid l, PurrAnimator a)
        {
            var view = EntityOf(a);
            if (view == null || view.runner != runner || view.Row < 0) return -1;
            var row = runner.RowOf(l.Local, view.Row);
            if (row < 0) return -1;
            var packet = runner.packet;
            var local = packet.Row((uint)l.Local, row, out _, true);
            if (local == null) return -1;
            var poses = packet.List(*(uint*)(local + l.Pose), (uint)l.PoseSize, out var count);
            if (poses == null || count == 0) return -1;
            var bones = Bones(a, runner, packet, local, l, count);
            ApplyPose(a, bones, poses, count, l);
            return count;
        }

        static void ApplyPose(PurrAnimator a, Transform[] bones, byte* poses, int count, Laid l)
        {
            var need = count * 10;
            var primed = a.PosePrimed && a.PoseBits != null && a.PoseBits.Length == need;
            if (!primed && (a.PoseBits == null || a.PoseBits.Length != need)) a.PoseBits = new uint[need];
            fixed (uint* was = a.PoseBits)
            {
                for (var b = 0; b < count; b++)
                {
                    var t = bones[b];
                    if (t == null) continue;
                    var at = poses + (long)b * l.PoseSize;
                    var p = (uint*)(at + l.PosePosition);
                    var q = (uint*)(at + l.PoseRotation);
                    var s = (uint*)(at + l.PoseScale);
                    var w = was + b * 10;
                    var went = !primed || w[0] != p[0] || w[1] != p[1] || w[2] != p[2]
                        || w[3] != q[0] || w[4] != q[1] || w[5] != q[2] || w[6] != q[3];
                    var grew = !primed || w[7] != s[0] || w[8] != s[1] || w[9] != s[2];
                    if (went)
                    {
                        w[0] = p[0]; w[1] = p[1]; w[2] = p[2];
                        w[3] = q[0]; w[4] = q[1]; w[5] = q[2]; w[6] = q[3];
                        t.SetLocalPositionAndRotation(*(Vector3*)p, *(Quaternion*)q);
                    }
                    if (grew)
                    {
                        w[7] = s[0]; w[8] = s[1]; w[9] = s[2];
                        t.localScale = *(Vector3*)s;
                    }
                }
            }
            a.PosePrimed = true;
        }

        /// <summary>How many PurrAnimators the last frame's plain C# goals were solved for, the same frame.</summary>
        internal static int AnimatorsAimed;

        static PurrEntityId[] aimedEntities = Array.Empty<PurrEntityId>();
        static PurrAnimator[] aimedAnimators = Array.Empty<PurrAnimator>();

        // Each frame once its views ran: the IK goals their plain C# set (PurrAnimator.SetIKPosition...) written directly
        // into each one's Animated.viewIK (purr_embed_local_field), the game's [Embed] views run only on those entities
        // without rebuilding the frame's view packet (purr_embed_late_views), and only those animators' poses read back
        // (purr_embed_read_local_field) and applied. Nothing where none set any.
        static void Late(PurrRunner runner)
        {
            AnimatorsAimed = 0;
            var aiming = PurrAnimator.Aiming;
            if (aiming.Count == 0) return;
            var l = Lay(runner);
            var wrote = 0;
            for (var i = 0; l != null && l.ViewIK >= 0 && i < aiming.Count; i++)
            {
                var a = aiming[i];
                if (a == null) continue;
                var view = EntityOf(a);
                if (view == null || view.runner != runner || view.Row < 0) continue;
                var ik = runner.LocalFieldBegin(l.ViewIKSize);
                if (ik == null) continue;
                // LookAt.head defaults to -1 (humanoid Head); BeginField zeroes the buffer
                *(int*)(ik + l.Look + l.LookHeadBone) = -1;
                if (a.GoalCount > 0)
                {
                    var handle = runner.LocalReserve(a.GoalCount * l.GoalSize, out var at);
                    for (var g = 0; g < a.GoalCount; g++)
                    {
                        var goal = a.Goals[g];
                        var to = at + (long)g * l.GoalSize;
                        *(int*)(to + l.GoalBone) = goal.Bone;
                        *(Vector3*)(to + l.GoalPosition) = goal.Position;
                        *(float*)(to + l.GoalPositionWeight) = goal.PositionWeight;
                        *(Quaternion*)(to + l.GoalRotation) = goal.Rotation;
                        *(float*)(to + l.GoalRotationWeight) = goal.RotationWeight;
                        *(Vector3*)(to + l.GoalHint) = goal.Hint;
                        *(float*)(to + l.GoalHintWeight) = goal.HintWeight;
                    }
                    *(uint*)(ik + l.Goals) = handle;
                }
                if (a.Looking)
                {
                    var look = ik + l.Look;
                    *(Vector3*)(look + l.LookPosition) = a.Look.Position;
                    *(float*)(look + l.LookWeight) = a.Look.Weight;
                    *(float*)(look + l.LookBody) = a.Look.BodyWeight;
                    *(float*)(look + l.LookHead) = a.Look.HeadWeight;
                    *(float*)(look + l.LookEyes) = a.Look.EyesWeight;
                    *(float*)(look + l.LookClamp) = a.Look.ClampWeight;
                }
                if (runner.LocalFieldSend(l.Local, l.ViewIK, view.entity.birth, view.entity.lineage, markWritten: false))
                {
                    if (wrote >= aimedEntities.Length)
                    {
                        var next = System.Math.Max(wrote + 1, aimedEntities.Length * 2);
                        Array.Resize(ref aimedEntities, next);
                        Array.Resize(ref aimedAnimators, next);
                    }
                    aimedEntities[wrote] = view.entity.id;
                    aimedAnimators[wrote] = a;
                    wrote++;
                }
            }
            if (wrote > 0)
            {
                fixed (PurrEntityId* ids = aimedEntities)
                {
                    if (runner.LateViews(ids, (uint)wrote))
                    {
                        for (var i = 0; i < wrote; i++)
                        {
                            var a = aimedAnimators[i];
                            var id = aimedEntities[i];
                            var poses = runner.ReadLocalField(l.Local, l.Pose, id.birth, id.lineage, out var size);
                            var count = poses != null ? (int)(size / (uint)l.PoseSize) : 0;
                            if (count <= 0) continue;
                            var bones = a.Bones;
                            if (bones == null || bones.Length != count)
                            {
                                var view = EntityOf(a);
                                var row = view != null && view.Row >= 0 ? runner.RowOf(l.Local, view.Row) : -1;
                                var local = row >= 0 ? runner.packet.Row((uint)l.Local, row, out _, true) : null;
                                if (local == null) continue;
                                bones = Bones(a, runner, runner.packet, local, l, count);
                            }
                            ApplyPose(a, bones, poses, count, l);
                            AnimatorsAimed++;
                        }
                    }
                }
                for (var i = 0; i < wrote; i++) aimedAnimators[i] = null;
            }
            // Only drop goals that belonged to this runner (or objects with no runner / destroyed), so another runner's
            // queued goals in the same frame stay intact
            var kept = 0;
            for (var i = 0; i < aiming.Count; i++)
            {
                var a = aiming[i];
                if (a == null) continue;
                var view = EntityOf(a);
                if (view != null && view.runner != null && view.runner != runner)
                {
                    aiming[kept++] = a;
                    continue;
                }
                a.Aimless();
            }
            if (kept < aiming.Count) aiming.RemoveRange(kept, aiming.Count - kept);
        }

        // The object's bones in the match's order, found by their paths under it once a controller (Transform.Find);
        // and Unity's own Animator turned off, which would pose them otherwise
        static Transform[] Bones(PurrAnimator a, PurrRunner runner, PurrPacket packet, byte* local, Laid l, int count)
        {
            var controller = Controller(local, l);
            if (a.Bones != null && a.Bones.Length == count && ReferenceEquals(a.BonesOf, l) && a.BonesController == controller) return a.Bones;
            ReleaseBones(a);
            a.PosePrimed = false;
            a.BonesOf = l;
            a.BonesController = controller;
            var bones = new Transform[count];
            PurrEntity[] boneEntities = null;
            var boneEntityCount = 0;
            var names = packet.List(*(uint*)(local + l.BoneNames), (uint)l.BoneNameSize, out var named);
            for (var b = 0; b < count && b < named; b++)
            {
                var path = packet.Text(*(uint*)(names + (long)b * l.BoneNameSize));
                var bone = string.IsNullOrEmpty(path) ? null : a.transform.Find(path);
                bones[b] = bone;
                if (bone != null && bone.TryGetComponent<PurrEntity>(out var pe))
                {
                    pe.Posed = true;
                    if (boneEntities == null) boneEntities = new PurrEntity[count];
                    boneEntities[boneEntityCount++] = pe;
                }
            }
            if (boneEntities != null)
            {
                Array.Resize(ref boneEntities, boneEntityCount);
                a.BoneEntities = boneEntities;
            }
            a.Bones = bones;
            if (a.Shows == null && a.TryGetComponent<Animator>(out var unitys) && unitys.enabled) unitys.enabled = false;
            return bones;
        }

        // What plain C# reads of a PurrAnimator: its row and its local row as the frame has them, once a frame
        internal static bool Read(PurrRunner runner, Component of, IdentityAnimated into)
        {
            if (runner == null || !(of is PurrAnimator a) || into == null) return false;
            var view = EntityOf(a);
            if (view == null || view.runner != runner || view.Row < 0) return false;
            if (ReferenceEquals(into.Runner, runner) && into.Serial == runner.PacketSerial && into.Row == view.Row) return true;
            var l = Lay(runner);
            if (l == null) return false;
            runner.RowOf(l.Type, view.Row); // Asked first: asking may write the packet again
            var mainRow = runner.RowOf(l.Type, view.Row);
            var localRow = runner.RowOf(l.Local, view.Row);
            if (mainRow < 0 || localRow < 0) return false;
            var packet = runner.packet;
            var main = packet.Row((uint)l.Type, mainRow, out _);
            var local = packet.Row((uint)l.Local, localRow, out _, true);
            if (main == null || local == null) return false;
            into.Speed = *(float*)(main + l.Speed);
            into.ApplyRootMotion = main[l.ApplyRootMotion] != 0;
            var rp = (float*)(main + l.RootPosition);
            into.RootPosition = new Vector3(rp[0], rp[1], rp[2]);
            var rr = (float*)(main + l.RootRotation);
            into.RootRotation = new Quaternion(rr[0], rr[1], rr[2], rr[3]);
            var hashes = (int*)packet.List(*(uint*)(local + l.ParameterHashes), 4, out var parameters);
            var values = (float*)packet.List(*(uint*)(main + l.Values), 4, out var valueCount);
            var weights = (float*)packet.List(*(uint*)(main + l.Weights), 4, out var weightCount);
            var transitions = packet.List(*(uint*)(local + l.Transitions), (uint)l.TransitionSize, out var layers);
            var states = packet.List(*(uint*)(local + l.States), (uint)l.StateSize, out var stateInfos);
            var names = packet.List(*(uint*)(local + l.LayerNames), (uint)l.LayerNameSize, out var nameCount);
            var keys = packet.List(*(uint*)(local + l.Keys), (uint)l.KeySize, out var keyCount);
            into.Room(parameters, layers, keyCount);
            for (var i = 0; i < parameters; i++)
            {
                into.ParameterHashes[i] = hashes[i];
                into.Values[i] = i < valueCount ? values[i] : 0;
            }
            for (var i = 0; i < layers; i++)
            {
                into.Weights[i] = i == 0 ? 1 : i < weightCount ? weights[i] : 0;
                into.LayerNames[i] = i < nameCount ? packet.Text(*(uint*)(names + (long)i * l.LayerNameSize), into.LayerNames[i]) : null;
                into.Current[i] = i < stateInfos ? State(states + (long)i * l.StateSize, l, out _) : default;
                var next = -1;
                into.Next[i] = layers + i < stateInfos ? State(states + (long)(layers + i) * l.StateSize, l, out next) : default;
                into.InTransition[i] = next >= 0;
                var t = transitions + (long)i * l.TransitionSize;
                into.Transitions[i] = into.InTransition[i]
                    ? IdentityAnimated.Transition(*(int*)(t + l.TransitionNameHash), *(float*)(t + l.TransitionDuration), *(float*)(t + l.TransitionTime), t[l.TransitionAny] != 0)
                    : default;
            }
            for (var i = 0; i < keyCount; i++)
            {
                var k = keys + (long)i * l.KeySize;
                into.StateHashes[i] = *(int*)(k + l.KeyHash);
                into.StatePaths[i] = *(int*)(k + l.KeyPath);
                into.StateLayers[i] = *(int*)(k + l.KeyLayer);
            }
            into.Runner = runner;
            into.Serial = runner.PacketSerial;
            into.Row = view.Row;
            return true;
        }

        static AnimatorStateInfo State(byte* at, Laid l, out int state)
        {
            state = *(int*)(at + l.StateIndex);
            if (state < 0) return default;
            return IdentityAnimated.State(*(int*)(at + l.StateFull), *(int*)(at + l.StateShort), *(int*)(at + l.StateTag),
                *(float*)(at + l.StateTime), *(float*)(at + l.StateLength), *(float*)(at + l.StateSpeed),
                *(float*)(at + l.StateMultiplier), at[l.StateLoop] != 0);
        }
    }
}
#endif
