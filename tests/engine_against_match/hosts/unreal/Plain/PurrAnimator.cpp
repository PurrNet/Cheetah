#include "PurrAnimator.h"

#include "Animation/AnimNotifyQueue.h"

UPurrAnimatorComponent::UPurrAnimatorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bWantsInitializeComponent = true;
}

USkeletalMeshComponent* UPurrAnimatorComponent::Mesh() const
{
	TInlineComponentArray<USkeletalMeshComponent*> All(GetOwner());
	for (USkeletalMeshComponent* One : All)
		if (One->GetAnimInstance() || One->AnimClass) return One;
	return All.Num() ? All[0] : nullptr;
}

// There's no window here to have seen it
void UPurrAnimatorComponent::InitializeComponent()
{
	Super::InitializeComponent();
	if (Mesh()) Mesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void UPurrAnimatorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Mesh()) AddTickPrerequisiteComponent(Mesh());
}

template <typename T>
void UPurrAnimatorComponent::Set(FName Parameter, T Value)
{
	UAnimInstance* On = Mesh()->GetAnimInstance();
	const FProperty* Its = On->GetClass()->FindPropertyByName(Parameter);
	checkf(Its, TEXT("The Animation Blueprint has no variable %s"), *Parameter.ToString());
	if (const FBoolProperty* Bool = CastField<FBoolProperty>(Its)) Bool->SetPropertyValue_InContainer(On, Value != 0);
	else if (const FNumericProperty* Number = CastField<FNumericProperty>(Its))
	{
		void* At = Number->ContainerPtrToValuePtr<void>(On);
		if (Number->IsFloatingPoint()) Number->SetFloatingPointPropertyValue(At, double(Value));
		else Number->SetIntPropertyValue(At, int64(Value));
	}
}

void UPurrAnimatorComponent::SetFloat(FName Parameter, float Value) { Set(Parameter, Value); }
void UPurrAnimatorComponent::SetInteger(FName Parameter, int32 Value) { Set(Parameter, Value); }

float UPurrAnimatorComponent::GetFloat(FName Parameter) const
{
	const UAnimInstance* On = Mesh()->GetAnimInstance();
	const FProperty* Its = On->GetClass()->FindPropertyByName(Parameter);
	checkf(Its, TEXT("The Animation Blueprint has no variable %s"), *Parameter.ToString());
	if (const FBoolProperty* Bool = CastField<FBoolProperty>(Its)) return Bool->GetPropertyValue_InContainer(On);
	const FNumericProperty* Number = CastFieldChecked<FNumericProperty>(Its);
	const void* At = Number->ContainerPtrToValuePtr<void>(On);
	return Number->IsFloatingPoint() ? float(Number->GetFloatingPointPropertyValue(At)) : float(Number->GetSignedIntPropertyValue(At));
}

FString UPurrAnimatorComponent::GetCurrentStateName(int32 Layer) const
{
	UAnimInstance* On = Mesh()->GetAnimInstance();
	const FName Is = On ? On->GetCurrentStateName(Layer) : NAME_None;
	return Is.IsNone() ? FString() : Is.ToString();
}

void UPurrAnimatorComponent::TickComponent(float Seconds, ELevelTick Kind, FActorComponentTickFunction* By)
{
	Super::TickComponent(Seconds, Kind, By);
	const USkeletalMeshComponent* Of = Mesh();
	if (!Of || !Of->GetAnimInstance()) return;
	// As they're now: what hears one may change them
	const TArray<FAnimNotifyEventReference> Said = Of->GetAnimInstance()->NotifyQueue.AnimNotifies;
	for (const FAnimNotifyEventReference& One : Said)
		if (const FAnimNotifyEvent* Is = One.GetNotify()) Plain::Hear(GetOwner(), Is->NotifyName.ToString());
}
