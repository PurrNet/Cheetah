#include "Swordsman.h"

ASwordsman::ASwordsman()
{
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

// Sets this tick's parameters, so it runs before the animators step
void ASwordsman::Drive()
{
	const int64 Now = Match::Tick();
	if (Now == 2) Animator->SetFloat(Speed, 200);
	if (Now == 20) Animator->SetFloat("speed", 0); // A name is the same in capitals or small letters
	if (Now == 30)
	{
		Animator->SetTrigger(FName(*FString::Printf(TEXT("Swing%d"), Combo)));
		Animator->SetBool(Params::Guard, true);
		Animator->SetInteger(TEXT("Combo"), Combo + 1);
	}
	if (Now > 40 && Now < 50) Animator->SetFloat(Speed, 100, 0.1f, Match::DeltaTime());
	if (Now == 60) Animator->Play(Combo > 1 ? TEXT("Taunt") : TEXT("Idle"));
	if (Now == 61 && Animator->HasState(0, FName(TEXT("Taunt")))) Taunt();
	if (Now == 80)
	{
		Animator->SetLayerWeight(Animator->GetLayerIndex(TEXT("Upper")), 0.5f);
		Animator->SetPlayRate(2);
		Animator->SetApplyRootMotion(!Animator->GetApplyRootMotion());
	}
	if (Now == 90)
	{
		Animator->SetIKPosition(TEXT("hand_r"), GetActorLocation() + FVector(30, 0, 120));
		Animator->SetIKPositionWeight(TEXT("hand_r"), 1);
	}
}

// Reads what this tick played, so it runs after
void ASwordsman::Watch()
{
	const int64 Now = Match::Tick();
	if (Now == 2 || Now == 12 || Now == 30 || Now == 31 || Now == 45 || Now == 62 || Now == 80 || Now == 100)
	{
		const FAnimatorStateInfo State = Animator->GetCurrentAnimatorStateInfo(0);
		UE_LOG(LogTemp, Display, TEXT("%lld: %s %.2f of %.2f, speed %.1f, combo %d, guard %d, busy %d"), Now, *Animator->GetCurrentStateName(), State.NormalizedTime, State.Length,
			Animator->GetFloat(Speed), Animator->GetInteger(TEXT("Combo")), Animator->GetBool(Params::Guard), Busy());
	}
	if (Now == 12) UE_LOG(LogTemp, Display, TEXT("it went %s and is at %.1f"), *Animator->GetDeltaPosition().ToString(), GetActorLocation().X);
	if (Now == 31) UE_LOG(LogTemp, Display, TEXT("%.2f of a blend of %.2f s, to swing %d"), Animator->GetAnimatorTransitionInfo().NormalizedTime, Animator->GetAnimatorTransitionInfo().Duration,
		Animator->GetNextAnimatorStateInfo().IsName(TEXT("Swing1")));
	if (Now == 80) UE_LOG(LogTemp, Display, TEXT("upper at %.2f, rate %.0f, applies %d"), Animator->GetLayerWeight(1), Animator->GetPlayRate(), Animator->GetApplyRootMotion());
	if (Now == 90) UE_LOG(LogTemp, Display, TEXT("its hand is at %s, reaching"), *Animator->GetSocketLocation(TEXT("hand_r")).ToString());
	if (Now == 100)
	{
		Match::Spawn<AKnife>(Animator->GetSocketTransform(TEXT("Hand_R")));
		UE_LOG(LogTemp, Display, TEXT("its hand is at %s, %.1f over its hips; a tail %d"), *Animator->GetSocketLocation(TEXT("hand_r")).ToString(),
			Animator->GetSocketLocation(TEXT("hand_r")).Z - Animator->GetBoneLocation(TEXT("pelvis")).Z,
			Animator->DoesSocketExist(TEXT("tail")));
	}
}

void ASwordsman::Stepped(const FFootstep& Step)
{
	Steps++;
	UE_LOG(LogTemp, Display, TEXT("%lld: its %s foot, %.1f, is step %d"), Match::Tick(), *Step.Foot, Step.Loudness, Steps);
}

void AOnlooker::Guard()
{
	if (!Held || !Held->Animator) return;
	if (UPurrAnimatorComponent* Anim = Held->Animator; Match::Tick() == 110) Anim->SetPlayRate(0);
	if (Match::Tick() == 115)
	{
		const UPurrAnimatorComponent* Anim = Held->FindComponentByClass<UPurrAnimatorComponent>();
		UE_LOG(LogTemp, Display, TEXT("held in %s, at %.0f"), *Anim->GetCurrentStateName(), Anim->GetPlayRate());
		Held->Animator->Rebind();
	}
	if (Match::Tick() == 118) UE_LOG(LogTemp, Display, TEXT("and now in %s, %.2f"), *Held->Animator->GetCurrentStateName(), Held->Animator->GetFloat(ASwordsman::Speed));
}
