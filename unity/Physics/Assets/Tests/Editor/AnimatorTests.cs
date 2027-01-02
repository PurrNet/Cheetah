// PurrAnimator's editor half and what plain C# reads of it: Unity's StringToHash is the
// CRC-32 the lowering and the bake assume; a controller made here, on a model made here, exported as the match's
// animator reads it (PurrAnimators); Unity's AnimatorStateInfo and AnimatorTransitionInfo laid over as the package
// fills them; and an Animator made the package's by its menu. This project has Unity's animation module for these.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using Unity.Collections.LowLevel.Unsafe;
using UnityEditor;
using UnityEditor.Animations;
using UnityEngine;
using Object = UnityEngine.Object;
using IdentityAnimated = PurrNet.Cheetah.IdentityAnimated;
using PurrAnimator = PurrNet.Cheetah.PurrAnimator;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;
using StateBits = PurrNet.Cheetah.StateBits;
using TransitionBits = PurrNet.Cheetah.TransitionBits;

namespace Yard.EditorTests
{
    public class AnimatorTests
    {
        const string Folder = "Assets/AnimatorTests";

        [TearDown]
        public void Gone()
        {
            AssetDatabase.DeleteAsset(Folder);
        }

        static uint Crc32(string text)
        {
            var crc = 0xFFFFFFFFu;
            foreach (var b in Encoding.UTF8.GetBytes(text))
            {
                crc ^= b;
                for (var k = 0; k < 8; k++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
            }
            return ~crc;
        }

        [Test]
        public void StringToHashIsTheCrc32OfTheNamesUtf8()
        {
            foreach (var name in new[] { "", "Punch", "Speed", "Base Layer", "Base Layer.Jab", "Base Layer.Air.Rise", "HitboxOn", "Attack", "Ünïcødé 跳" })
                Assert.AreEqual((int)Crc32(name), Animator.StringToHash(name), name);
        }

        // The package's own copies of the two structs' fields are Unity's, field for field: names, types and offsets
        static void Alike(Type mine, Type unitys)
        {
            var a = mine.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
            var b = unitys.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
            Assert.AreEqual(b.Length, a.Length, $"{unitys.Name} has as many fields as the package's copy");
            Assert.AreEqual(UnsafeUtility.SizeOf(unitys), UnsafeUtility.SizeOf(mine), $"{unitys.Name} is as big as the package's copy");
            foreach (var f in b)
            {
                var g = Array.Find(a, x => Same(x.Name, f.Name));
                Assert.IsNotNull(g, $"{unitys.Name}.{f.Name} has its copy");
                Assert.AreEqual(f.FieldType, g.FieldType, $"{unitys.Name}.{f.Name}'s type");
                Assert.AreEqual(UnsafeUtility.GetFieldOffset(f), UnsafeUtility.GetFieldOffset(g), $"{unitys.Name}.{f.Name}'s offset");
            }
        }

        // m_FullPath and fullPath, m_HasFixedDuration and hasFixedDuration
        static bool Same(string mine, string unitys) => string.Equals("m_" + mine, unitys, StringComparison.OrdinalIgnoreCase);

        [Test]
        public void UnitysStateAndTransitionInfoAreLaidOverAsThePackageFillsThem()
        {
            Alike(typeof(StateBits), typeof(AnimatorStateInfo));
            Alike(typeof(TransitionBits), typeof(AnimatorTransitionInfo));
            var info = IdentityAnimated.State(Animator.StringToHash("Base Layer.Jab"), Animator.StringToHash("Jab"), Animator.StringToHash("Attack"),
                0.375f, 0.5f, 1.5f, 2, true);
            Assert.AreEqual(Animator.StringToHash("Base Layer.Jab"), info.fullPathHash);
            Assert.AreEqual(Animator.StringToHash("Jab"), info.shortNameHash);
            Assert.IsTrue(info.IsName("Jab"));
            Assert.IsTrue(info.IsName("Base Layer.Jab"));
            Assert.IsFalse(info.IsName("Idle"));
            Assert.IsTrue(info.IsTag("Attack"));
            Assert.AreEqual(0.375f, info.normalizedTime);
            Assert.AreEqual(0.5f, info.length);
            Assert.AreEqual(1.5f, info.speed);
            Assert.AreEqual(2f, info.speedMultiplier);
            Assert.IsTrue(info.loop);
            var t = IdentityAnimated.Transition(Animator.StringToHash("Quick"), 0.25f, 0.5f, true);
            Assert.IsTrue(t.IsUserName("Quick"));
            Assert.AreEqual(0.25f, t.duration);
            Assert.AreEqual(0.5f, t.normalizedTime);
            Assert.IsTrue(t.anyState);
            Assert.AreEqual(DurationUnit.Fixed, t.durationUnit);
        }

        // A model of three Transforms (Fighter, Hips, Hips/Hand) saved as a prefab with its generic avatar in it, its root
        // motion Hips'
        static (GameObject model, Avatar avatar) Model()
        {
            var o = new GameObject("Fighter");
            var hips = new GameObject("Hips").transform;
            hips.SetParent(o.transform, false);
            hips.localPosition = new Vector3(0, 1, 0);
            var hand = new GameObject("Hand").transform;
            hand.SetParent(hips, false);
            hand.localPosition = new Vector3(0.5f, 0, 0);
            hand.localRotation = Quaternion.Euler(0, 0, 90);
            var avatar = AvatarBuilder.BuildGenericAvatar(o, "Hips");
            avatar.name = "FighterAvatar";
            var path = Folder + "/Fighter.prefab";
            var prefab = PrefabUtility.SaveAsPrefabAsset(o, path);
            Object.DestroyImmediate(o);
            AssetDatabase.AddObjectToAsset(avatar, prefab);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(path);
            return (AssetDatabase.LoadAssetAtPath<GameObject>(path), AssetDatabase.LoadAssetAtPath<Avatar>(path));
        }

        // A clip of one Transform's position going from one place to another, its three curves as Unity's Animation
        // window writes them (a curve not given is 0 where Unity plays it)
        static AnimationClip Clip(string name, bool loop, float length, string path, Vector3 from, Vector3 to)
        {
            var clip = new AnimationClip { name = name, frameRate = 30 };
            for (var i = 0; i < 3; i++)
                AnimationUtility.SetEditorCurve(clip, EditorCurveBinding.FloatCurve(path, typeof(Transform), "m_LocalPosition." + "xyz"[i]), AnimationCurve.Linear(0, from[i], length, to[i]));
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            settings.loopTime = loop;
            AnimationUtility.SetAnimationClipSettings(clip, settings);
            AssetDatabase.CreateAsset(clip, $"{Folder}/{name}.anim");
            return clip;
        }

        [Test]
        public void WholeFrameDurationsKeepThePeakAndFractionalOnesKeepTheEndpoint()
        {
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var middle = Clip("Middle", false, 27f / 45, "Hips/Hand", Vector3.zero, Vector3.right);
            PurrAnimators.Frames(middle, out var frames, out var rate);
            Assert.AreEqual(37, frames);
            Assert.AreEqual(16, 12f / 45 * rate, 1e-5f, "the peak lands on a sample");

            var longer = Clip("Longer", false, 0.6000001f, "Hips/Hand", Vector3.zero, Vector3.right);
            PurrAnimators.Frames(longer, out frames, out rate);
            Assert.AreEqual(38, frames, "one float above the whole-frame duration needs another interval");
            Assert.AreEqual(longer.length, (frames - 1) / rate, 1e-7f);
        }

        static string Guid(Object o, out long id)
        {
            Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(o, out string guid, out id), $"{o.name} is an asset");
            return guid;
        }

        [Test]
        public void OmittedControllerExplainsOnlyItsOwnScriptAndClipWarnings()
        {
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Moves.controller");
            var clip = Clip("Jab", false, 1, "Hips/Hand", Vector3.zero, Vector3.right);
            AnimationUtility.SetAnimationEvents(clip, new[] { new AnimationEvent { time = 0.25f, functionName = "HitboxOn" } });
            controller.layers[0].stateMachine.AddState("Jab").motion = clip;
            AssetDatabase.SaveAssets();
            const string cause = "Fighter has a PurrAnimator whose avatar is saved inside the scene or prefab";
            const string missing = "`Boxer.Drive` never runs: no GameObject in a scene or prefab has Boxer and PurrAnimator together";
            const string unsent = "nothing sends 'HitboxOn', so this handler never runs";
            var other = missing.Replace("Boxer", "Other");
            var unrelated = unsent.Replace("HitboxOn", "Score");
            PurrSaid Said(string text, string severity = "warning") =>
                new PurrSaid { severity = severity, text = text, shown = $"Game.cs: {severity}: {text}\n    = note: more" };
            string[] Left(params PurrSaid[] all)
            {
                var messages = new List<PurrSaid>(all);
                PurrAnimators.RemoveCascadeWarnings(messages);
                foreach (var said in messages) Assert.AreEqual($"Game.cs: {said.severity}: {said.text}\n    = note: more", said.shown);
                return messages.Select(said => said.severity + " " + said.text).ToArray();
            }
            CollectionAssert.AreEqual(new[] { "warning " + other, "warning " + unrelated, "error " + unsent, "warning " + cause },
                Left(Said(missing), Said(unsent), Said(other), Said(unrelated), Said(unsent, "error"),
                    Said(cause + ". Omitted controller: " + Folder + "/Moves.controller | Boxer")));
            CollectionAssert.AreEqual(new[] { "warning " + missing, "warning " + unsent }, Left(Said(missing), Said(unsent)));
        }

        [Test]
        public void LastBuildsMissingAvatarRetiresItsExportWithoutWarning()
        {
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var avatar = Model().avatar;
            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Moves.controller");
            controller.layers[0].stateMachine.AddState("Punch").motion =
                Clip("Punch", false, 1, "Hips/Hand", Vector3.zero, Vector3.right);
            AssetDatabase.SaveAssets();
            var cg = Guid(controller, out var cid);
            var ag = Guid(avatar, out var aid);
            var pair = Path.Combine(PurrNet.Cheetah.Unity.PurrLibrary.BuildFolder, "animators",
                PurrAnimators.PairName(cg, cid, ag, aid));
            Assert.IsTrue(PurrAnimators.Export(cg, cid, ag, aid, new HashSet<string>()));
            Assert.IsTrue(File.Exists(pair + ".txt"));
            AssetDatabase.RemoveObjectFromAsset(avatar);
            Object.DestroyImmediate(avatar);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(Folder + "/Fighter.prefab");
            Assert.IsFalse(PurrAnimators.Export(cg, cid, ag, aid, new HashSet<string>()));
            UnityEngine.TestTools.LogAssert.NoUnexpectedReceived();
            Assert.IsFalse(File.Exists(pair + ".txt"));
            Assert.IsFalse(File.Exists(pair + ".json"));
        }

        [TestCase(null)]
        [TestCase("Hips/Hand")]
        [TestCase("")]
        public void UnboundTransformPathsRefuseTheExportEvenAfterACachedPose(string validPath)
        {
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var avatar = Model().avatar;
            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Moves.controller");
            var state = controller.layers[0].stateMachine.AddState("Punch");
            state.motion = Clip("Punch", false, 1, "Hips/Hand", Vector3.zero, Vector3.right);
            AssetDatabase.SaveAssets();
            var cg = Guid(controller, out var cid);
            var ag = Guid(avatar, out var aid);
            var manifest = Path.Combine(PurrNet.Cheetah.Unity.PurrLibrary.BuildFolder, "animators",
                PurrAnimators.PairName(cg, cid, ag, aid) + ".txt");
            Assert.IsTrue(PurrAnimators.Export(cg, cid, ag, aid, new HashSet<string>()));
            Assert.IsTrue(File.Exists(manifest));

            var miss = Clip("Miss", false, 1, validPath ?? "Pelvis/Hand", Vector3.zero, Vector3.right);
            if (validPath != null)
            {
                AnimationUtility.SetEditorCurve(miss, EditorCurveBinding.FloatCurve("Pelvis/Hand", typeof(Transform),
                    "m_LocalPosition.x"), AnimationCurve.Linear(0, 0, 1, 1));
            }
            state.motion = miss;
            EditorUtility.SetDirty(state);
            AssetDatabase.SaveAssets();
            var done = new HashSet<string>();
            UnityEngine.TestTools.LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex(
                "Clip 'Miss'.*'Pelvis/Hand'.*imported root 'Fighter'.*Fighter.prefab.*Use the Avatar"));
            Assert.IsFalse(PurrAnimators.Export(cg, cid, ag, aid, done));
            Assert.IsEmpty(done, "another controller sharing this clip must also validate it");
            Assert.IsFalse(File.Exists(manifest), "the previous pose must no longer be usable");
        }

        [Test]
        public void EventOnlyAndBoundRestClipsExportWithoutBoneTracks()
        {
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var avatar = Model().avatar;
            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Still.controller");
            var machine = controller.layers[0].stateMachine;
            var rest = new Vector3(0.5f, 0, 0);
            machine.AddState("Rest").motion = Clip("Rest", false, 1, "Hips/Hand", rest, rest);
            var cue = new AnimationClip { name = "Cue" };
            AssetDatabase.CreateAsset(cue, Folder + "/Cue.anim");
            AnimationUtility.SetAnimationEvents(cue, new[] { new AnimationEvent { time = 0, functionName = "Signal" } });
            machine.AddState("Cue").motion = cue;
            AssetDatabase.SaveAssets();
            var cg = Guid(controller, out var cid);
            var ag = Guid(avatar, out var aid);
            var done = new HashSet<string>();
            Assert.IsTrue(PurrAnimators.Export(cg, cid, ag, aid, done));
            Assert.AreEqual(2, done.Count);
            var folder = Path.Combine(PurrNet.Cheetah.Unity.PurrLibrary.BuildFolder, "animators");
            foreach (var name in done)
                Assert.AreEqual(24, File.ReadAllBytes(Path.Combine(folder, name + ".clip")).Length);
            var cueName = Guid(cue, out var id) + "_" + PurrAnimators.Id(id) + "_" + ag + "_" + PurrAnimators.Id(aid);
            StringAssert.Contains("Signal", File.ReadAllText(Path.Combine(folder, cueName + ".json")));
        }

        static AnimationCurve Steps(float first, float then, float last, float slope = 0) => new AnimationCurve(
            new Keyframe(0, first, slope, slope), new Keyframe(0.25f, then, slope, slope), new Keyframe(0.5f, last, slope, slope));

        [Test]
        public void AControllerIsExportedAsTheMatchsAnimatorReadsIt()
        {
            AssetDatabase.DeleteAsset(Folder);
            AssetDatabase.CreateFolder("Assets", "AnimatorTests");
            var (model, avatar) = Model();
            Assert.IsNotNull(model);
            Assert.IsNotNull(avatar);
            // Idle raises the hand a unit in a second, round and round; Step moves the model a unit forward in half a
            // second, which is root motion (a clip made in code has it only on the model's own Transform); Jab, the hand out, with an event half way
            var idle = Clip("Idle", true, 1, "Hips/Hand", new Vector3(0.5f, 0, 0), new Vector3(0.5f, 1, 0));
            var step = Clip("Step", false, 0.5f, "", Vector3.zero, new Vector3(0, 0, 1));
            var jab = Clip("Jab", false, 0.5f, "Hips/Hand", new Vector3(0.5f, 0, 0), new Vector3(1, 0, 0));
            AnimationUtility.SetAnimationEvents(jab, new[] { new AnimationEvent { time = 0.25f, functionName = "HitboxOn", floatParameter = 0.25f, intParameter = 3, stringParameter = "Hand" } });
            // Jab turns a hitbox on for its middle too, and sizes it, makes a body heavier, a lamp brighter and swaps a sprite
            AnimationUtility.SetEditorCurve(jab, EditorCurveBinding.FloatCurve("Hips/Hand/Hitbox", typeof(GameObject), "m_IsActive"), Steps(0, 1, 0, float.PositiveInfinity));
            AnimationUtility.SetEditorCurve(jab, EditorCurveBinding.FloatCurve("Hips/Hand/Hitbox", typeof(BoxCollider), "m_Size.x"), Steps(1, 2.5f, 1));
            AnimationUtility.SetEditorCurve(jab, EditorCurveBinding.FloatCurve("", typeof(PurrRigidbody), "m_Mass"), Steps(3, 3, 3));
            AnimationUtility.SetEditorCurve(jab, EditorCurveBinding.FloatCurve("", typeof(Light), "m_Intensity"), Steps(0, 1, 0));
            AnimationUtility.SetObjectReferenceCurve(jab, EditorCurveBinding.PPtrCurve("Hips", typeof(SpriteRenderer), "m_Sprite"),
                new[] { new ObjectReferenceKeyframe { time = 0 }, new ObjectReferenceKeyframe { time = 0.25f } });
            // and Step's event names an Object, which the match doesn't carry: said, once
            AnimationUtility.SetAnimationEvents(step, new[] { new AnimationEvent { time = 0.25f, functionName = "Dust", objectReferenceParameter = idle } });
            AssetDatabase.SaveAssets();

            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Fighter.controller");
            controller.AddParameter("Speed", AnimatorControllerParameterType.Float);
            controller.AddParameter("Punch", AnimatorControllerParameterType.Trigger);
            var root = controller.layers[0].stateMachine;
            var moveState = controller.CreateBlendTreeInController("Move", out var tree, 0);
            tree.blendType = BlendTreeType.Simple1D;
            tree.blendParameter = "Speed";
            tree.useAutomaticThresholds = false;
            tree.AddChild(step, 1); // Out of order: Unity keeps a 1D tree's children by threshold
            tree.AddChild(idle, 0);
            var jabState = root.AddState("Jab");
            jabState.motion = jab;
            jabState.tag = "Attack";
            jabState.speed = 1.5f;
            var air = root.AddStateMachine("Air");
            var rise = air.AddState("Rise");
            rise.motion = step;
            root.defaultState = moveState;
            var punch = moveState.AddTransition(jabState);
            punch.AddCondition(AnimatorConditionMode.If, 0, "Punch");
            punch.hasExitTime = false;
            punch.duration = 0.125f;
            var back = jabState.AddTransition(moveState);
            back.hasExitTime = true;
            back.exitTime = 1;
            back.duration = 0.25f;
            back.interruptionSource = TransitionInterruptionSource.Destination;
            var muted = jabState.AddTransition(rise);
            muted.mute = true; // Left out, as Unity leaves it
            rise.AddExitTransition().hasExitTime = true;
            root.AddStateMachineTransition(air, moveState); // Air's way out
            var mask = new AvatarMask();
            mask.transformCount = 2;
            mask.SetTransformPath(0, "Hips");
            mask.SetTransformActive(0, false);
            mask.SetTransformPath(1, "Hips/Hand");
            mask.SetTransformActive(1, true);
            AssetDatabase.CreateAsset(mask, Folder + "/Hand.mask");
            controller.AddLayer("Lean");
            var layers = controller.layers;
            layers[1].blendingMode = AnimatorLayerBlendingMode.Additive;
            layers[1].defaultWeight = 0.5f;
            layers[1].avatarMask = mask;
            controller.layers = layers;
            controller.layers[1].stateMachine.AddState("Lean").motion = jab;
            EditorUtility.SetDirty(controller);
            AssetDatabase.SaveAssets();

            var controllerGuid = Guid(controller, out var controllerId);
            var avatarGuid = Guid(avatar, out var avatarId);
            var pair = PurrAnimators.PairName(controllerGuid, controllerId, avatarGuid, avatarId);
            var folder = Path.Combine(PurrNet.Cheetah.Unity.PurrLibrary.BuildFolder, "animators");
            foreach (var old in Directory.Exists(folder) ? Directory.GetFiles(folder) : Array.Empty<string>()) File.Delete(old);
            UnityEngine.TestTools.LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("event \"Dust\" of the clip Step .* has an Object parameter, which isn't supported"));
            Assert.IsTrue(PurrAnimators.Export(controllerGuid, controllerId, avatarGuid, avatarId, new HashSet<string>()), "the pair is exported");
            var text = File.ReadAllText(Path.Combine(folder, pair + ".json"));
            var beside = File.ReadAllLines(Path.Combine(folder, pair + ".txt"));
            Debug.Log("[measured] the controller's export:\n" + text); // What it wrote, for a reader of the run's log

            // As purr's baker reads it (compiler/src/bake_animators.h): a machine, a state and a motion by its place, a
            // parameter and a clip by its name, a row a line
            void Has(string what) => StringAssert.Contains(what, text);
            Assert.IsTrue(text.StartsWith($"{{\n  \"name\": \"K_{pair}\",\n  \"called\": \"{Folder}/Fighter.controller\",\n", StringComparison.Ordinal), text);
            Has("  \"parameters\": [\n    { \"name\": \"Speed\", \"kind\": \"Float\", \"value\": 0 },\n    { \"name\": \"Punch\", \"kind\": \"Trigger\", \"value\": 0 }\n  ],\n");
            // Base Layer's machine, Air in it with its way out, and Lean's
            Has("  \"machines\": [\n    { \"parent\": -1, \"defaultState\": 0, \"entries\": [] },\n" +
                "    { \"parent\": 0, \"defaultState\": 2, \"entries\": [], \"outs\": [{ \"destination\": 0, \"destinationMachine\": -1, \"exit\": false, \"conditions\": [] }] },\n" +
                "    { \"parent\": -1, \"defaultState\": 3, \"entries\": [] }\n  ],\n");
            Has("  \"layers\": [\n    { \"name\": \"Base Layer\", \"weight\": 1, \"blending\": \"Override\", \"machine\": 0, \"anys\": [], \"synced\": -1, \"syncedTiming\": false },\n" +
                "    { \"name\": \"Lean\", \"weight\": 0.5, \"blending\": \"Additive\", \"machine\": 2, \"anys\": [], \"mask\": [false, true], \"synced\": -1, \"syncedTiming\": false }\n  ],\n");
            // Move -> Jab on Punch; Jab -> Move by its exit time (the muted one left out); Rise -> Exit
            Has("    { \"name\": \"Move\", \"path\": \"Base Layer.Move\", \"tag\": \"\", \"machine\": 0, \"motion\": 0, ");
            Has("\"transitions\": [{ \"destination\": 1, \"destinationMachine\": -1, \"exit\": false, \"conditions\": [{ \"mode\": \"If\", \"parameter\": \"Punch\", \"threshold\": 0 }], \"hasExitTime\": false, \"exitTime\": ");
            Has("    { \"name\": \"Jab\", \"path\": \"Base Layer.Jab\", \"tag\": \"Attack\", \"machine\": 0, \"motion\": 3, \"speed\": 1.5, \"cycleOffset\": 0, \"mirror\": false, " +
                "\"transitions\": [{ \"destination\": 0, \"destinationMachine\": -1, \"exit\": false, \"conditions\": [], \"hasExitTime\": true, \"exitTime\": 1, \"fixedDuration\": true, " +
                "\"duration\": 0.25, \"offset\": 0, \"interruption\": \"Destination\", \"orderedInterruption\": true, \"canTransitionToSelf\": true }] },\n");
            Has("    { \"name\": \"Rise\", \"path\": \"Base Layer.Air.Rise\", \"tag\": \"\", \"machine\": 1, ");
            Has("\"transitions\": [{ \"destination\": -1, \"destinationMachine\": -1, \"exit\": true, \"conditions\": [], \"hasExitTime\": true");
            Has("    { \"name\": \"Lean\", \"path\": \"Lean.Lean\", ");
            // Move's tree, its children by threshold: Idle at 0, Step at 1
            Has("  \"motions\": [\n    { \"kind\": \"Blend1D\", \"parameterX\": \"Speed\", \"children\": [" +
                "{ \"motion\": 1, \"position\": [0, 0], \"timeScale\": 1, \"cycleOffset\": 0, \"mirror\": false }, " +
                "{ \"motion\": 2, \"position\": [1, 0], \"timeScale\": 1, \"cycleOffset\": 0, \"mirror\": false }], \"normalized\": false },\n");
            var idleName = Guid(idle, out var idleId) + "_" + PurrAnimators.Id(idleId) + "_" + avatarGuid + "_" + PurrAnimators.Id(avatarId);
            Has($"    {{ \"clip\": \"C_{idleName}\" }}");
            var turned = model.transform.Find("Hips/Hand").localRotation; // As the prefab keeps it
            Has("  \"bones\": [\n    { \"name\": \"Hips\", \"parent\": -1, \"position\": [0, 1, 0], \"rotation\": [0, 0, 0, 1], \"scale\": [1, 1, 1], \"mirror\": -1, \"mirrorFix\": [0, 0, 0, 1] },\n" +
                $"    {{ \"name\": \"Hips/Hand\", \"parent\": 0, \"position\": [0.5, 0, 0], \"rotation\": [0, 0, {PurrAnimators.Num(turned.z)}, {PurrAnimators.Num(turned.w)}], \"scale\": [1, 1, 1], \"mirror\": -1, \"mirrorFix\": [0, 0, 0, 1] }}\n  ],\n");
            Has("  \"human\": [],\n  \"unityStates\": true\n}\n");
            StringAssert.StartsWith("PURRANIM 7 ", beside[0]);
            StringAssert.StartsWith("clips ", beside[1]);
            Assert.AreEqual($"in {Folder}/Fighter.controller", beside[2]);
            // What Jab sets that isn't a pose, each with the least and the most of its keys, whether it swaps things and the keys
            // of what may be the match's: one that isn't straight between two is sampled 60 times a second
            var jabName = Guid(jab, out var jabId) + "_" + PurrAnimators.Id(jabId) + "_" + avatarGuid + "_" + PurrAnimators.Id(avatarId);
            var size = Steps(1, 2.5f, 1);
            var sized = string.Join(" ", Enumerable.Range(0, 31).Select(i => $"{PurrAnimators.Num(i / 60f)}:{PurrAnimators.Num(size.Evaluate(i / 60f))}:{(i == 30 ? 1 : 0)}"));
            CollectionAssert.AreEquivalent(new[]
            {
                $"curve\tJab\t{Folder}/Jab.anim\tGameObject\tm_IsActive\t0\t1\tHips/Hand/Hitbox\t{jabName}\t0\t0:0:1 0.25:1:1 0.5:0:1",
                $"curve\tJab\t{Folder}/Jab.anim\tBoxCollider\tm_Size.x\t1\t2.5\tHips/Hand/Hitbox\t{jabName}\t0\t" + sized,
                $"curve\tJab\t{Folder}/Jab.anim\tPurrRigidbody\tm_Mass\t3\t3\t\t{jabName}\t0\t0:3:0 0.25:3:0 0.5:3:1",
                $"curve\tJab\t{Folder}/Jab.anim\tLight\tm_Intensity\t0\t1\t\t{jabName}\t0\t",
                $"curve\tJab\t{Folder}/Jab.anim\tSpriteRenderer\tm_Sprite\t0\t1\tHips\t{jabName}\t1\t",
            }, beside.Skip(3));
            Assert.AreEqual(4, beside[1].Split(' ').Length, "three clips: " + beside[1]);

            // Idle: 61 samples, the hand's alone a track, its y at each; looping, not rooted
            var idleSaid = File.ReadAllText(Path.Combine(folder, idleName + ".json"));
            Debug.Log("[measured] a clip's export:\n" + idleSaid);
            Assert.AreEqual($"{{ \"name\": \"C_{idleName}\", \"called\": \"{Guid(idle, out _)}_{PurrAnimators.Id(idleId)}\", \"file\": \"animators/{idleName}.clip\", \"length\": 1, \"loop\": true, " +
                "\"frames\": 61, \"tracks\": 1, \"trackOf\": [-1, 0], \"rooted\": false, \"events\": [] }\n", idleSaid);
            var bytes = File.ReadAllBytes(Path.Combine(folder, idleName + ".clip"));
            Assert.AreEqual("PURRCLIP", Encoding.ASCII.GetString(bytes, 0, 8));
            Assert.AreEqual(1u, BitConverter.ToUInt32(bytes, 8));
            Assert.AreEqual(1u, BitConverter.ToUInt32(bytes, 12));
            Assert.AreEqual(61u, BitConverter.ToUInt32(bytes, 16));
            Assert.AreEqual(0u, BitConverter.ToUInt32(bytes, 20));
            Assert.AreEqual(24 + 61 * 10 * 4, bytes.Length);
            float Sample(int frame, int value) => BitConverter.ToSingle(bytes, 24 + (frame * 10 + value) * 4);
            Assert.AreEqual(0.5f, Sample(0, 0), "the hand's x at rest");
            Assert.AreEqual(0f, Sample(0, 1), 1e-6f);
            Assert.AreEqual(0.5f, Sample(30, 1), 1e-5f, "half way up at half a second");
            Assert.AreEqual(Quaternion.Euler(0, 0, 90).z, Sample(30, 5), 1e-6f, "its rotation is its rest's");

            // Jab: its event, by its Function
            var jabSaid = File.ReadAllText(Path.Combine(folder, jabName + ".json"));
            StringAssert.Contains("\"length\": 0.5, \"loop\": false, \"frames\": 31, \"tracks\": 1, ", jabSaid);
            StringAssert.Contains("\"events\": [{ \"time\": 0.25, \"function\": \"HitboxOn\", \"float\": 0.25, \"int\": 3, \"string\": \"Hand\" }] }", jabSaid);

            // Step: the model's way forward is root motion, a unit in its half second
            var stepName = Guid(step, out var stepId) + "_" + PurrAnimators.Id(stepId) + "_" + avatarGuid + "_" + PurrAnimators.Id(avatarId);
            var stepSaid = File.ReadAllText(Path.Combine(folder, stepName + ".json"));
            StringAssert.Contains("\"rooted\": true, \"events\": [{ \"time\": 0.25, \"function\": \"Dust\", \"float\": 0, \"int\": 0, \"string\": \"\" }] }", stepSaid);
            var stepBytes = File.ReadAllBytes(Path.Combine(folder, stepName + ".clip"));
            var tracks = (int)BitConverter.ToUInt32(stepBytes, 12);
            Assert.AreEqual(1u, BitConverter.ToUInt32(stepBytes, 20));
            var rootAt = 24 + 31 * tracks * 10 * 4;
            Assert.AreEqual(24 + 31 * tracks * 10 * 4 + 31 * 7 * 4, stepBytes.Length);
            Assert.AreEqual(0f, BitConverter.ToSingle(stepBytes, rootAt + 2 * 4), 1e-6f, "the root starts where it is");
            Assert.AreEqual(1f, BitConverter.ToSingle(stepBytes, rootAt + (30 * 7 + 2) * 4), 1e-3f, "and ends a unit forward");

            // Exported again only once something it's of changes
            Assert.IsFalse(PurrAnimators.Export(controllerGuid, controllerId, avatarGuid, avatarId, new HashSet<string>()), "current: not exported again");
            jabState.speed = 2;
            EditorUtility.SetDirty(controller);
            AssetDatabase.SaveAssets();
            Assert.IsTrue(PurrAnimators.Export(controllerGuid, controllerId, avatarGuid, avatarId, new HashSet<string>()), "the controller changed: exported again");
            StringAssert.Contains("\"speed\": 2,", File.ReadAllText(Path.Combine(folder, pair + ".json")));
        }

        [Test]
        public void AnAnimatorIsMadeThePackagesWithItsValues()
        {
            var o = new GameObject("Fighter");
            try
            {
                var controller = new AnimatorController { name = "Fighter" };
                var animator = o.AddComponent<Animator>();
                animator.runtimeAnimatorController = controller;
                animator.applyRootMotion = true;
                animator.enabled = false;
                var made = PurrAnimatorMenu.MakeSimulated(animator, false) as PurrAnimator;
                Assert.IsNotNull(made);
                Assert.AreSame(controller, made.runtimeAnimatorController);
                Assert.IsTrue(made.applyRootMotion);
                Assert.IsFalse(made.enabled, "one that was off is off");
                Assert.IsNull(made.avatar);
                Assert.IsFalse(o.TryGetComponent<Animator>(out _), "Unity's Animator is removed");
                // Outside a match it reads as Unity's does before it plays
                Assert.AreEqual(0f, made.GetFloat("Speed"));
                Assert.AreEqual(1f, made.GetLayerWeight(0));
                Assert.AreEqual(0, made.layerCount);
                Assert.IsFalse(made.isInitialized);
                Assert.IsNull(made.GetBoneTransform(HumanBodyBones.Head));
                Assert.AreEqual(0, made.GetCurrentAnimatorStateInfo(0).fullPathHash);
            }
            finally { Object.DestroyImmediate(o); }
        }

        // The C# half of a frame's pose: each bone's local position, rotation and scale set from the pose's floats, as
        // PurrAnimatorsShown does, for 8 fighters of 60 bones. What the match's side costs is measured natively
        [Test]
        public void EightFightersOfSixtyBonesArePosedInAFrame()
        {
            var roots = new List<GameObject>();
            var bones = new List<Transform>();
            try
            {
                for (var f = 0; f < 8; f++)
                {
                    var o = new GameObject("Fighter" + f);
                    roots.Add(o);
                    var parent = o.transform;
                    for (var b = 0; b < 60; b++)
                    {
                        var t = new GameObject("Bone" + b).transform;
                        t.SetParent(b % 6 == 0 ? o.transform : parent, false);
                        parent = t;
                        bones.Add(t);
                    }
                }
                var pose = new float[bones.Count * 10];
                for (var i = 0; i < bones.Count; i++)
                {
                    pose[i * 10 + 6] = 1;
                    pose[i * 10 + 7] = pose[i * 10 + 8] = pose[i * 10 + 9] = 1;
                }
                var best = double.MaxValue;
                var clock = new System.Diagnostics.Stopwatch();
                for (var run = 0; run < 50; run++)
                {
                    for (var i = 0; i < bones.Count; i++) pose[i * 10] = run * 0.001f + i * 0.0001f;
                    clock.Restart();
                    for (var i = 0; i < bones.Count; i++)
                    {
                        var at = i * 10;
                        bones[i].SetLocalPositionAndRotation(new Vector3(pose[at], pose[at + 1], pose[at + 2]), new Quaternion(pose[at + 3], pose[at + 4], pose[at + 5], pose[at + 6]));
                        bones[i].localScale = new Vector3(pose[at + 7], pose[at + 8], pose[at + 9]);
                    }
                    clock.Stop();
                    best = Math.Min(best, clock.Elapsed.TotalMilliseconds);
                }
                Debug.Log($"[measured] 8 fighters of 60 bones posed: {best * 1000:F1} us a frame, the least of 50 (the Transforms' writes)");
                Assert.Less(best, 5, "posing 480 bones takes well under a frame");
            }
            finally
            {
                foreach (var o in roots) Object.DestroyImmediate(o);
            }
        }
    }
}
