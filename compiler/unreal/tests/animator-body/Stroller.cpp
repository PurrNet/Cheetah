#include "Stroller.h"

void AStroller::Aim()
{
	const int64 Now = Match::Tick();
	if (Now == 100) SetActorScale3D(FVector(2)); // Its hand is as much larger, and as much farther from where it is
	if (Now != 12 && Now != 50 && Now != 90 && Now != 120) return;
	FHitResult Hit;
	const FVector Hand = Animator->GetSocketLocation(TEXT("hand_r"));
	if (Match::LineTrace(Hit, Hand + FVector(0, 0, 300), Hand)) // Its shape of the last tick, which the step ahead moves
	{
		UE_LOG(LogTemp, Display, TEXT("%lld: the %s of %s, head %d, none %d, at %.1f of %.1f"), Now, *Hit.BoneName.ToString(), Hit.GetActor() == this ? TEXT("it") : TEXT("another"), Hit.BoneName == TEXT("Head"),
			Hit.BoneName == NAME_None, Hit.ImpactPoint.Z, Hand.Z);
		if (Hit.BoneName == TEXT("HAND_R")) UE_LOG(LogTemp, Display, TEXT("by its name in capitals, over %.1f"), Animator->GetBoneLocation(FName(*Hit.BoneName.ToString())).X);
	}
	UE_LOG(LogTemp, Display, TEXT("%lld: walked to %.1f, %.1f up"), Now, GetActorLocation().X, GetActorLocation().Z);
}

void ARoller::Walk()
{
	Animator->SetFloat(TEXT("Speed"), 200);
	if (Match::Tick() == 82) Match::SetTimeScale(0.5f); // As fast in each step, and half as many steps
	if (Match::Tick() == 98) Match::SetTimeScale(1);
	if (Match::Tick() == 100) Animator->SetApplyRootMotion(false);
}

void ASpecter::Haunt()
{
	Animator->SetFloat(TEXT("Speed"), 200);
	if (Match::Tick() == 50) Capsule->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	if (Match::Tick() == 50 || Match::Tick() == 80) UE_LOG(LogTemp, Display, TEXT("%lld: the ghost is %s the wall"), Match::Tick(), GetActorLocation().X > 150 ? TEXT("past") : TEXT("at"));
}

void ARoller::Look()
{
	if (Match::Tick() == 20 || Match::Tick() == 80 || Match::Tick() == 98) UE_LOG(LogTemp, Display, TEXT("%lld: at %.0f cm/s, %.0f"), Match::Tick(), Body->GetPhysicsLinearVelocity().X, GetActorLocation().X);
}
