#include "PurrAnimClips.h"

#include "Animation/AnimComposite.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/MemStack.h"

namespace
{
	template <typename T>
	void Put(TArray<uint8>& Out, const T& Is)
	{
		Out.Append(reinterpret_cast<const uint8*>(&Is), sizeof Is);
	}

	void Put(TArray<uint8>& Out, const FVector& V)
	{
		for (const double Is : { V.X, V.Y, V.Z })
		{
			Put(Out, float(Is) + 0.f); // With no -0, so the same pose is the same bytes
		}
	}

	void Put(TArray<uint8>& Out, const FQuat& Q)
	{
		const FQuat Its = Q.GetNormalized();
		for (const double Is : { Its.X, Its.Y, Its.Z, Its.W })
		{
			Put(Out, float(Is) + 0.f);
		}
	}
}

FPurrAnimClip::FPurrAnimClip(const FPurrAnimGraph& Graph, const FPurrAnimGraph::FClip& Clip, const USkeletalMesh* Mesh)
{
	const UAnimSequenceBase* Of = Clip.Of;
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Of);
	const int32 Bones = Mesh->GetRefSkeleton().GetNum();
	const double Whole = Of ? Of->GetPlayLength() : 0;
	Length = Whole > 0 ? Whole : 1;
	Frames = Whole > 0 && Clip.Frame == INDEX_NONE ? FMath::Max(Of->GetNumberOfSampledKeys(), 2) : 1;
	Rate = Frames > 1 ? (Frames - 1) / Length : 1;
	bRooted = Graph.bExtractsRoot && Frames > 1 && !Clip.bAdds && Of->HasRootMotion();
	TrackOf.Init(INDEX_NONE, Graph.Bones.Num());
	const double Holds = Clip.Frame == INDEX_NONE || !Of ? 0 : FMath::Clamp(Of->GetSamplingFrameRate().AsSeconds(Clip.Frame), 0.0, Whole);
	const auto At = [&](int32 Frame) { return Frame == 0 ? Holds : Frame == Frames - 1 ? Whole : Frame / Rate; };

	TArray<FTransform> Poses; // Each frame's, a bone after the other
	Poses.Reserve(Frames * Bones);
	if (Of)
	{
		const FMemMark Mark(FMemStack::Get());
		TArray<FBoneIndexType> All;
		for (int32 b = 0; b < Bones; b++)
		{
			All.Add(FBoneIndexType(b));
		}
		FBoneContainer Container(All, UE::Anim::FCurveFilterSettings(), *const_cast<USkeletalMesh*>(Mesh));
		Container.SetUseRAWData(true); // As it was imported: its compressed data may not be there yet
		// A mesh space turn is on the mesh, and the match has them on the Actor, which the mesh is turned on
		const FQuat Turned = Sequence && Clip.bAdds && Sequence->AdditiveAnimType == AAT_RotationOffsetMeshSpace ? Graph.Bones[0].Rest.GetRotation() : FQuat::Identity;
		for (int32 Frame = 0; Frame < Frames; Frame++)
		{
			const FMemMark Its(FMemStack::Get());
			FCompactPose Pose;
			Pose.SetBoneContainer(&Container);
			FBlendedCurve Curve;
			Curve.InitFrom(Container);
			UE::Anim::FStackAttributeContainer Attributes;
			if (Clip.bAdds)
			{
				Pose.ResetToAdditiveIdentity();
			}
			else
			{
				Pose.ResetToRefPose();
			}
			FAnimationPoseData Into(Pose, Curve, Attributes);
			FAnimExtractContext When(At(Frame), bRooted);
			When.bExtractWithRootMotionProvider = false;
			Of->GetAnimationPose(Into, When);
			for (int32 b = 0; b < Bones; b++)
			{
				const FCompactPoseBoneIndex Index = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(b));
				FTransform& Is = Poses.Add_GetRef(Index.IsValid() ? Pose[Index] : Clip.bAdds ? FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector) : Mesh->GetRefSkeleton().GetRefBonePose()[b]);
				Is.SetRotation(Turned * Is.GetRotation() * Turned.Inverse());
			}
		}
	}
	TArray<int32> Moved; // Each track's bone
	for (int32 b = 0; b < Bones && Of; b++)
	{
		const FTransform Rests = Clip.bAdds ? FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector) : Graph.Bones[b + 1].Rest;
		for (int32 Frame = 0; Frame < Frames; Frame++)
		{
			if (!Poses[Frame * Bones + b].Equals(Rests, 1e-5))
			{
				TrackOf[b + 1] = Moved.Add(b);
				break;
			}
		}
	}
	Tracks = Moved.Num();

	Samples.Append(reinterpret_cast<const uint8*>("PURRCLIP"), 8);
	Put(Samples, uint32(1));
	Put(Samples, uint32(Tracks));
	Put(Samples, uint32(Frames));
	Put(Samples, uint32(bRooted ? 1 : 0));
	for (int32 Frame = 0; Frame < Frames; Frame++)
	{
		for (const int32 b : Moved)
		{
			const FTransform& Is = Poses[Frame * Bones + b];
			Put(Samples, Is.GetLocation());
			Put(Samples, Is.GetRotation());
			Put(Samples, Is.GetScale3D());
		}
	}
	for (int32 Frame = 0; bRooted && Frame < Frames; Frame++) // How far the Actor went since it started
	{
		FAnimExtractContext When(0.0, true);
		When.bExtractWithRootMotionProvider = false;
		const FTransform& On = Graph.Bones[0].Rest;
		const FTransform Went = On.Inverse() * (Frame ? Of->ExtractRootMotionFromRange(0, At(Frame), When) : FTransform::Identity) * On;
		Put(Samples, Went.GetLocation());
		Put(Samples, Went.GetRotation());
	}
}

namespace
{
	// When each curve of an animation may turn: at its keys, and where a composite's parts begin and end
	void EachTurn(const UAnimSequenceBase* Of, TFunctionRef<void(FName, double)> Do)
	{
		for (const FFloatCurve& One : Of->GetCurveData().FloatCurves)
		{
			Do(One.GetName(), 0);
			for (const FRichCurveKey& Key : One.FloatCurve.GetConstRefOfKeys())
			{
				Do(One.GetName(), Key.Time);
			}
		}
		const UAnimComposite* Whole = Cast<UAnimComposite>(Of);
		for (const FAnimSegment& Part : Whole ? Whole->AnimationTrack.AnimSegments : TArray<FAnimSegment>())
		{
			const UAnimSequenceBase* Its = Part.GetAnimReference();
			const double Rate = Part.GetValidPlayRate(), Takes = (Part.AnimEndTime - Part.AnimStartTime) / FMath::Abs(Rate);
			for (int32 Round = 0; Its && Round < FMath::Max(Part.LoopingCount, 1); Round++)
			{
				const double Start = Part.StartPos + Round * Takes;
				EachTurn(Its, [&](FName Name, double At)
				{
					Do(Name, Start);
					Do(Name, Start + Takes);
					if (At > Part.AnimStartTime && At < Part.AnimEndTime)
					{
						Do(Name, Start + (Rate > 0 ? At - Part.AnimStartTime : Part.AnimEndTime - At) / FMath::Abs(Rate));
					}
				});
			}
		}
	}

	constexpr double Beside = 0.00001; // As near to a key as is still before it

	// Keys from one time to another that go between them as a curve does, without the last
	void Follow(TArray<FPurrAnimCurve::FKey>& Out, TFunctionRef<double(double)> At, double From, double Is, double To, double Then, double Near, int32 Halves)
	{
		bool bEven = true;
		for (const double Part : { 0.25, 0.5, 0.75 })
		{
			bEven &= FMath::Abs(At(FMath::Lerp(From, To, Part)) - FMath::Lerp(Is, Then, Part)) <= Near;
		}
		if (bEven || Halves == 0)
		{
			Out.Add({ From, Is, false });
			return;
		}
		const double Half = (From + To) / 2, Its = At(Half);
		Follow(Out, At, From, Is, Half, Its, Near, Halves - 1);
		Follow(Out, At, Half, Its, To, Then, Near, Halves - 1);
	}
}

TSet<FName> FPurrAnimCurve::NamesOf(const UAnimSequenceBase* Of)
{
	TSet<FName> Out;
	if (Of)
	{
		EachTurn(Of, [&Out](FName Name, double) { Out.Add(Name); });
	}
	return Out;
}

// As the engine evaluates them: an additive animation's are what they differ by from its base pose's
TArray<FPurrAnimCurve> FPurrAnimCurve::Of(const FPurrAnimGraph::FClip& Clip, const USkeletalMesh* Mesh, TFunctionRef<bool(FName)> Wanted)
{
	TArray<FPurrAnimCurve> Out;
	const double Whole = Clip.Of ? Clip.Of->GetPlayLength() : 0;
	TMap<FName, TArray<double>> Turns;
	if (Clip.Of)
	{
		EachTurn(Clip.Of, [&](FName Name, double At) { if (Wanted(Name)) Turns.FindOrAdd(Name).Add(FMath::Clamp(At, 0.0, Whole)); });
	}
	if (Turns.IsEmpty())
	{
		return Out;
	}
	Turns.KeySort(FNameLexicalLess());
	const FMemMark Mark(FMemStack::Get());
	TArray<FBoneIndexType> Root;
	Root.Add(0);
	FBoneContainer Container(Root, UE::Anim::FCurveFilterSettings(), *const_cast<USkeletalMesh*>(Mesh));
	Container.SetUseRAWData(true);
	for (TPair<FName, TArray<double>>& Its : Turns)
	{
		const auto At = [&](double Time)
		{
			const FMemMark One(FMemStack::Get());
			FCompactPose Pose;
			Pose.SetBoneContainer(&Container);
			Pose.ResetToRefPose();
			FBlendedCurve Curve;
			Curve.InitFrom(Container);
			UE::Anim::FStackAttributeContainer Attributes;
			FAnimationPoseData Into(Pose, Curve, Attributes);
			FAnimExtractContext When(Time, false);
			When.bExtractWithRootMotionProvider = false;
			Clip.Of->GetAnimationPose(Into, When);
			return double(Curve.Get(Its.Key));
		};
		FPurrAnimCurve& Is = Out.AddDefaulted_GetRef();
		Is.Name = Its.Key;
		if (Clip.Frame != INDEX_NONE || Whole <= 0) // It holds one
		{
			Is.Keys.Add({ 0, At(Clip.Frame == INDEX_NONE ? 0 : FMath::Clamp(Clip.Of->GetSamplingFrameRate().AsSeconds(Clip.Frame), 0.0, Whole)), true });
			continue;
		}
		TArray<double>& Times = Its.Value;
		Times.Append({ 0, Whole });
		Times.Sort();
		double Last = 0;
		for (int32 i = 0; i + 1 < Times.Num(); i++)
		{
			const double From = Times[i], To = Times[i + 1];
			if (To - From <= 3 * Beside)
			{
				Times[i + 1] = i + 2 < Times.Num() ? From : To; // Two keys at one time
				continue;
			}
			const double Starts = At(From + Beside), Ends = At(To - Beside), Near = FMath::Max(0.0005 * FMath::Max(FMath::Abs(Starts), FMath::Abs(Ends)), 0.00001);
			const double Is0 = FMath::Abs(At(From) - Starts) <= Near ? At(From) : Starts;
			if (Is.Keys.Num() && !Is.Keys.Last().bHolds && FMath::Abs(Last - Is0) > Near) // It jumps here
			{
				Is.Keys.Add({ From, Last, false });
			}
			bool bHolds = true;
			for (const double Part : { 0.25, 0.5, 0.75, 1.0 })
			{
				bHolds &= FMath::Abs(At(FMath::Lerp(From + Beside, To - Beside, Part)) - Starts) <= 0.000001;
			}
			if (!bHolds)
			{
				Follow(Is.Keys, At, From, Is0, To, Ends, Near, 8);
			}
			else if (Is.Keys.IsEmpty() || !Is.Keys.Last().bHolds || Is.Keys.Last().Value != Starts)
			{
				Is.Keys.Add({ From, Starts, true });
			}
			Last = Ends;
		}
		const double Ends = At(Whole);
		if (!Is.Keys.Last().bHolds)
		{
			Is.Keys.Add({ Whole, Last, false });
		}
		if (FMath::Abs(Ends - Last) > 0.0001)
		{
			Is.Keys.Add({ Whole, Ends, true });
		}
	}
	return Out;
}
