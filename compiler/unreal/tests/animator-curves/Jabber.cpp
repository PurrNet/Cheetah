#include "Jabber.h"

AJabber::AJabber()
{
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

void AJabber::Drive()
{
	if (Match::Tick() == 10) Animator->Play(TEXT("Jab"));
	if (Match::Tick() == 50) Animator->CrossFadeInFixedTime(TEXT("Idle"), 0.1f);
}

void AJabber::Watch()
{
	const int64 Now = Match::Tick();
	if (Now == 9 || (Now > 20 && Now < 60 && Now % 5 == 0)) UE_LOG(LogTemp, Display, TEXT("%lld: it reaches %.2f, with %.1f"), Now, Animator->GetCurveValue(Reach), Power);
}

void ACornerman::Watch()
{
	if (!Of || Match::Tick() != 35) return;
	UE_LOG(LogTemp, Display, TEXT("round %d is %.1f, and it reaches %.2f"), Round, Of->Animator->GetCurveValue(FName(*FString::Printf(TEXT("Round%d"), Round))), Of->Animator->GetCurveValue("reach"));
}
