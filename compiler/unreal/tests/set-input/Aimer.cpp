#include "Aimer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"

void AAimer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsOwner()) return;
	Aim.Yaw += GetWorld()->GetFirstPlayerController()->GetInputAxisValue(TEXT("Turn"));
	Aim.bFire = true;
	Session::SetInput(Aim);
}

void AAimer::Walk(const FAimInput& In)
{
	Turn(In, 90);
	AddActorWorldOffset(FVector(In.Move.X, In.Move.Y, 0) * Match::DeltaTime());
	if (In.bFire && Input::Started(JumpAction)) Shots++;
	if (In.Target)
	{
		In.Target->Follow(In);
		Mark = In.Target;
	}
}

// By value, and by another name
void AAimer::Look(FAimInput In)
{
	const FAimInput& Now = In;
	auto Again = Now;
	bCrouched = Again.Stance == EAimStance::Crouch;
	if (Wish(Again) > 1) Send(FPushed{.By = Now.Yaw});
}

void AAimer::Act(const FAimInput& In) { Facing += In.Lean.Right; }

void AQuickAimer::Act(const FAimInput& In)
{
	Super::Act(In);
	Facing *= 2;
}

void AAimer::Begin(const FAimInput& In) { Facing = In.Yaw; }

void AAimer::Push(const FAimInput& In, const FPushed& E) { Facing += E.By * In.Yaw; }

void AAimer::Turn(const FAimInput& In, float Speed) { Facing = In.Yaw * Speed; }

void AAimer::Follow(const FAimInput& In) { Facing = In.Yaw; }
