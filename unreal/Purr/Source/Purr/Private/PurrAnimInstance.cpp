#include "PurrAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PurrAnimator.h"

// Known before the mesh is posed for the first time, which Unreal does as it makes this
void UPurrAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	Animator = GetOwningActor() ? GetOwningActor()->FindComponentByClass<UPurrAnimatorComponent>() : nullptr;
}

void UPurrAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (Animator)
	{
		Animator->Hear(NotifyQueue);
	}
}

void FPurrAnimInstanceProxy::Initialize(UAnimInstance* Instance)
{
	FAnimInstanceProxy::Initialize(Instance);
	bLearnt = false;
}

// Which bone of the match's each of the mesh's is, and what of the mesh each montage slot is over
void FPurrAnimInstanceProxy::Learn(const UAnimInstance* Instance, const Purr::FAnimatorShown& Is)
{
	const USkeletalMeshComponent* Component = GetSkelMeshComponent();
	const USkeletalMesh* Asset = Component ? Component->GetSkeletalMeshAsset() : nullptr;
	if (bLearnt && Mesh.Get() == Asset && Controller == Is.Controller)
	{
		return;
	}
	bLearnt = true;
	Mesh = Asset;
	Controller = Is.Controller;
	BoneOf.Reset();
	Slots.Reset();
	Mixed.Reset();
	if (!Asset)
	{
		return;
	}
	const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
	for (int32 i = 0; i < Bones.GetNum(); i++)
	{
		BoneOf.Add(Is.Bones.IndexOfByKey(Bones.GetBoneName(i)));
	}
	const TArray<Purr::FAnimatorNames::FSlot>* Its = Is.Names ? Is.Names->Slots.Find(CastChecked<UPurrAnimInstance>(Instance)->Animator->Blueprint) : nullptr;
	for (const Purr::FAnimatorNames::FSlot& One : Its ? *Its : TArray<Purr::FAnimatorNames::FSlot>())
	{
		FSlot& Slot = Slots.AddDefaulted_GetRef();
		Slot.Name = One.Name;
		for (int32 i = 0; One.Bones.Num() && i < Bones.GetNum(); i++)
		{
			Slot.Bones.Add(One.Bones.FindRef(Bones.GetBoneName(i)));
		}
		RegisterSlotNodeWithAnimInstance(Slot.Name);
	}
	const TArray<Purr::FAnimatorNames::FMixed>* Nodes = Is.Names ? Is.Names->Curves.Find(CastChecked<UPurrAnimInstance>(Instance)->Animator->Blueprint) : nullptr;
	for (const Purr::FAnimatorNames::FMixed& One : Nodes ? *Nodes : TArray<Purr::FAnimatorNames::FMixed>())
	{
		FMixed& Node = Mixed.AddDefaulted_GetRef();
		using EKind = FMixed::EKind;
		const TPair<const TCHAR*, ECurveBlendOption::Type> Options[] = { { TEXT("Override"), ECurveBlendOption::Override }, { TEXT("DoNotOverride"), ECurveBlendOption::DoNotOverride }, { TEXT("ByWeight"), ECurveBlendOption::BlendByWeight },
			{ TEXT("Normalized"), ECurveBlendOption::NormalizeByWeight }, { TEXT("Greatest"), ECurveBlendOption::UseMaxValue }, { TEXT("Least"), ECurveBlendOption::UseMinValue }, { TEXT("Base"), ECurveBlendOption::UseBasePose } };
		Node.Kind = One.Kind == TEXT("Under") ? EKind::Under : One.Kind == TEXT("Layer") ? EKind::Layer : One.Kind == TEXT("Blend") ? EKind::Blend : One.Kind == TEXT("Adds") ? EKind::Adds : EKind::Layered;
		for (const TPair<const TCHAR*, ECurveBlendOption::Type>& Option : Options)
		{
			if (One.Kind == Option.Key) Node.By = Option.Value;
		}
		Node.Layer = One.Layer;
		Node.First = One.First;
		Node.Count = One.Count;
		Node.Weight = One.Weight;
		Node.Weighs = One.Weighs;
		Node.Fades = One.Fades;
		for (const TPair<FName, int32>& Of : One.Only)
		{
			Node.Only.Add(Of.Key, Of.Value - 1); // By the poses over the base's, as Unreal counts them
		}
	}
	// None reads another that isn't after it, whatever the file has
	for (int32 i = 0; i < Mixed.Num(); i++)
	{
		const bool bOwn = Mixed[i].Kind == FMixed::EKind::Under || Mixed[i].Kind == FMixed::EKind::Layer;
		if (!bOwn && (Mixed[i].Count <= 0 || Mixed[i].First <= i || Mixed[i].First + Mixed[i].Count > Mixed.Num()))
		{
			Mixed.Reset();
		}
	}
}

void FPurrAnimInstanceProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	UPurrAnimatorComponent* Animator = CastChecked<UPurrAnimInstance>(Instance)->Animator;
	const TSharedPtr<Purr::FAnimatorShown> Is = Animator ? Animator->Shown : nullptr;
	if (!Is)
	{
		return;
	}
	Learn(Instance, *Is);
	if (Is->bDrawn)
	{
		Pose = Is->Pose;
	}
	Curves.Reset();
	Fades = Is->Fades;
	for (const Purr::FAnimatorShown::FClip& Clip : Is->Clips)
	{
		const Purr::FAnimatorNames::FClip* Named = Is->Names ? Is->Names->Clips.Find(Clip.Hash) : nullptr;
		TObjectPtr<UAnimSequenceBase>* Known = Animator->Sequences.Find(Clip.Hash);
		if (!Known)
		{
			Known = &Animator->Sequences.Add(Clip.Hash, Named ? LoadObject<UAnimSequenceBase>(nullptr, *Named->Path) : nullptr);
		}
		const UAnimSequenceBase* Of = *Known;
		const float Length = Of ? Of->GetPlayLength() : 0;
		Curves.Add({ Of, Clip.Layer, Clip.Weight, Clip.Share, Named && Named->bLoop && Length > 0 ? FMath::Fmod(Clip.Time, Length) : FMath::Min(Clip.Time, Length) });
	}
}

float FPurrAnimInstanceProxy::SharesOf(int32 Layer) const
{
	float All = 0;
	for (const FCurves& One : Curves)
	{
		All += One.Layer == Layer ? One.Share : 0;
	}
	return FMath::Min(All, 1.0f);
}

// What the curves of a node come to, over what's under it, by Unreal's own ways to put them together. Part is how much of its
// layers is faded in (MixOf, packages/animator/curves.purr)
void FPurrAnimInstanceProxy::Mix(const FMixed& Node, const FBlendedCurve& Under, float Part, FBlendedCurve& Out) const
{
	using EKind = FMixed::EKind;
	Out.InitFrom(Under);
	if (Node.Kind == EKind::Under)
	{
		Out.CopyFrom(Under);
		return;
	}
	if (Node.Kind == EKind::Layer)
	{
		for (const FCurves& One : Curves)
		{
			if (One.Of && One.Layer == Node.Layer)
			{
				FBlendedCurve Its;
				Its.InitFrom(Under);
				One.Of->EvaluateCurveData(Its, FAnimExtractContext(double(One.Time)));
				Out.Accumulate(Its, One.Share / Part);
			}
		}
		Out.Accumulate(Under, 1 - SharesOf(Node.Layer) / Part); // A state with nothing in it
		return;
	}
	TArray<FBlendedCurve, TInlineAllocator<4>> Each;
	TArray<float, TInlineAllocator<4>> By;
	TArray<int32, TInlineAllocator<4>> Which;
	Each.Reserve(Node.Count); // (Mix has one of them by reference)
	Mix(Mixed[Node.First], Under, Part, Each.AddDefaulted_GetRef());
	By.Add(1);
	Which.Add(INDEX_NONE);
	for (int32 i = 1; i < Node.Count; i++)
	{
		const FMixed& Child = Mixed[Node.First + i];
		const float Shows = Child.Fades != INDEX_NONE ? SharesOf(Child.Fades) : Part;
		const float Weight = FMath::Clamp(Child.Weight * (Child.Weighs != INDEX_NONE ? Fades.FindRef(Child.Weighs) : 1) * Shows / Part, 0.0f, 1.0f);
		if (FAnimWeight::IsRelevant(Weight))
		{
			FBlendedCurve None;
			None.InitFrom(Under);
			Mix(Child, Node.Kind == EKind::Adds ? None : Each[0], Shows, Each.AddDefaulted_GetRef());
			By.Add(Weight);
			Which.Add(i - 1);
		}
	}
	if (Node.Kind == EKind::Layered && Each.Num() > 1)
	{
		TArray<const FBlendedCurve*, TInlineAllocator<4>> All;
		for (int32 i = 0; i < Each.Num(); i++)
		{
			UE::Anim::FNamedValueArrayUtils::RemoveByPredicate(Each[i], Node.Only, [Its = Which[i]](const UE::Anim::FCurveElement&, const UE::Anim::FCurveElementIndexed& Of) { return Of.Index != Its; });
			All.Add(&Each[i]);
		}
		BlendCurves(All, By, Out, Node.By);
		return;
	}
	Out.CopyFrom(Each[0]);
	for (int32 i = 1; i < Each.Num(); i++)
	{
		if (Node.Kind == EKind::Adds) Out.Accumulate(Each[i], By[i]);
		else Out.LerpTo(Each[i], By[i]);
	}
}

void FPurrAnimInstanceProxy::Update(float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	for (FSlot& Slot : Slots) // As a Slot node in the Animation Blueprint does
	{
		GetSlotWeight(Slot.Name, Slot.Weight, Slot.SourceWeight, Slot.TotalWeight);
		UpdateSlotNodeWeight(Slot.Name, Slot.Weight, 1.0f);
	}
}

bool FPurrAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const int32 OfMesh = Bones.MakeMeshPoseIndex(Bone).GetInt();
		const int32 Of = BoneOf.IsValidIndex(OfMesh) ? BoneOf[OfMesh] : INDEX_NONE;
		if (Pose.IsValidIndex(Of))
		{
			Output.Pose[Bone] = Pose[Of];
		}
	}
	if (Mixed.Num() && Curves.Num())
	{
		FBlendedCurve None, All;
		None.InitFrom(Output.Curve);
		Mix(Mixed[0], None, 1, All);
		Output.Curve.CopyFrom(All);
	}
	if (Mixed.Num() == 0)
	{
		for (const FCurves& One : Curves)
		{
			FBlendedCurve Its;
			Its.InitFrom(Output.Curve);
			if (One.Of) One.Of->EvaluateCurveData(Its, FAnimExtractContext(double(One.Time)));
			Output.Curve.Accumulate(Its, One.Weight);
		}
	}
	for (const FSlot& Slot : Slots)
	{
		if (Slot.Weight <= ZERO_ANIMWEIGHT_THRESH)
		{
			continue;
		}
		FPoseContext Under(Output);
		Under = Output;
		FAnimationPoseData From(Under), To(Output);
		SlotEvaluatePose(Slot.Name, From, Slot.SourceWeight, To, Slot.Weight, Slot.TotalWeight);
		if (Slot.Bones.Num())
		{
			for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
			{
				const int32 OfMesh = Bones.MakeMeshPoseIndex(Bone).GetInt();
				const float Part = Slot.Bones.IsValidIndex(OfMesh) ? Slot.Bones[OfMesh] : 0;
				FTransform Is = Under.Pose[Bone];
				Is.BlendWith(Output.Pose[Bone], Part);
				Output.Pose[Bone] = Is;
			}
		}
	}
	return true;
}
