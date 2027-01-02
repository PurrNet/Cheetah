#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "PurrAnimatorsShown.h"
#include "PurrAnimInstance.generated.h"

class UAnimSequenceBase;

/** Its own copy of what's shown, for the thread that poses the mesh. */
USTRUCT()
struct FPurrAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FPurrAnimInstanceProxy() = default;
	FPurrAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void Initialize(UAnimInstance* Instance) override;
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	struct FCurves // A sequence that's shown: its curves are blended here, for morph targets and materials
	{
		const UAnimSequenceBase* Of; // None for one this machine hasn't got
		int32 Layer;
		float Weight, Share, Time;
	};
	struct FMixed // How they go together, as the AnimGraph is drawn (Purr::FAnimatorNames::FMixed)
	{
		enum class EKind : uint8 { Under, Layer, Blend, Adds, Layered } Kind = EKind::Under;
		ECurveBlendOption::Type By = ECurveBlendOption::Override;
		int32 Layer = INDEX_NONE, First = 0, Count = 0;
		float Weight = 1;
		int32 Weighs = INDEX_NONE, Fades = INDEX_NONE;
		TBaseBlendedCurve<FDefaultAllocator, UE::Anim::FCurveElementIndexed> Only;
	};
	struct FSlot
	{
		FName Name;
		TArray<float> Bones; // The part of each of the mesh's bones it's over, none for all
		float Weight = 0, SourceWeight = 1, TotalWeight = 0;
	};
	void Learn(const UAnimInstance* Instance, const Purr::FAnimatorShown& Is);
	void Mix(const FMixed& Node, const FBlendedCurve& Under, float Part, FBlendedCurve& Out) const;
	float SharesOf(int32 Layer) const;

	uint32 Controller = 0;
	TWeakObjectPtr<const UObject> Mesh; // The Skeletal Mesh BoneOf is of
	TArray<int32> BoneOf;               // The match's for each of the mesh's, INDEX_NONE for one it hasn't
	TArray<FTransform> Pose;
	TArray<FCurves> Curves;
	TArray<FMixed> Mixed;               // None where what's shown adds up, as with one layer
	TMap<int32, float> Fades;           // The weight of each layer that a variable fades, where it shows
	TArray<FSlot> Slots;
	bool bLearnt = false;
};

/**
 * What a Skeletal Mesh Component runs while the match animates it, in its Animation Blueprint's place: the pose the match
 * worked out, the curves and notifies of what it plays, and this machine's own montages over it.
 */
UCLASS(Transient, NotBlueprintable, NotBlueprintType)
class UPurrAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPurrAnimInstance() { RootMotionMode = ERootMotionMode::IgnoreRootMotion; } // The match moved the Actor

	/** Who shows it. */
	UPROPERTY(Transient)
	TObjectPtr<class UPurrAnimatorComponent> Animator;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FPurrAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override { delete static_cast<FPurrAnimInstanceProxy*>(Proxy); }
};
