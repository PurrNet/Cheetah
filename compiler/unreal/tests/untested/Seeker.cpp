#include "Seeker.h"

void AHealth::Hurt(float By) { Hp -= By; }
bool AHealth::IsAlive() const { return Hp > 0; }

void ASeeker::Reads() { Read = Target->Hp; }
void ASeeker::Changes()
{
	Target->Hp -= 1;
	Spare->Hp = 3;
}
void ASeeker::Calls() { Target->Hurt(1); }
void ASeeker::Asks()
{
	if (Target->IsAlive()) Read = 1;
}
void ASeeker::Chain() { Read = Target->Next->Hp; }
void ASeeker::Elements()
{
	for (AHealth* Each : All) Read += Each->Hp;
	for (int32 I = 0; I < All.Num(); I++) Read += All[I]->Hp;
}
void ASeeker::Places()
{
	Read = Target->GetActorLocation().X + Plain->GetActorRotation().Yaw;
	Read += Spare->GetActorForwardVector().X;
}
void ASeeker::Moves()
{
	Target->SetActorLocation(FVector(1, 2, 3));
	Plain->AddActorWorldOffset(FVector(1, 0, 0));
}
void ASeeker::Attached() { Read = Target->GetAttachParentActor()->GetActorLocation().X; }
void ASeeker::Bodies() { Target->Body->AddImpulse(FVector(0, 0, 100)); }
void ASeeker::CastOnce() { Read = Cast<AHealth>(Plain)->Hp; }
void ASeeker::Stands()
{
	Read = Target->GetActorScale3D().X;
	if (Plain->IsAttachedTo(this)) Read = 1;
}
void ASeeker::Destroys() { Target->Destroy(); }
void ASeeker::Hides()
{
	Visibility::Set(Target, Visibility::CreateGroup(FAudience::None()));
	Visibility::Set(Spare, FAudience::None());
}
void ASeeker::Shows() { Visibility::Reset<UPurse>(Target); }
void ASeeker::Counts()
{
	TArray<AActor*> On;
	Plain->GetAttachedActors(On);
	Read = On.Num();
}

void ASeeker::If()
{
	if (Target) Read = Target->Hp;
	if (Spare != nullptr) Spare->Hp -= 1;
}
void ASeeker::Valid()
{
	if (IsValid(Target)) Target->Hurt(1);
	if (!IsValid(Spare)) return;
	Spare->Hurt(1);
}
void ASeeker::Returns()
{
	if (!Target) return;
	Read = Target->Hp;
	if (Target->IsAlive()) Target->Hurt(1);
}
void ASeeker::ReturnsNull()
{
	if (Target == nullptr || !Spare) return;
	Read = Target->Hp + Spare->Hp;
}
void ASeeker::And()
{
	if (Target && Target->Hp > 0) Target->Hp -= 1;
	if (Target && Target->Next) Read = Target->Next->Hp;
}
void ASeeker::Either() { Read = Target ? Target->Hp : 0; }
void ASeeker::Kept()
{
	const bool bHas = IsValid(Target);
	if (bHas) Read = Target->Hp;
	AHealth* Now = Target;
	if (!Now) return;
	Now->Hp -= 1;
}
void ASeeker::Declared()
{
	if (AHealth* Now = Target) Now->Hp -= 1;
	if (AHealth* After = Target ? Target->Next : nullptr) After->Hp -= 1;
}
void ASeeker::CastTo()
{
	if (AHealth* Now = Cast<AHealth>(Plain)) Now->Hp -= 1;
	AHealth* It = Cast<AHealth>(Plain);
	if (!It) return;
	Read = It->Hp;
}
void ASeeker::Loops()
{
	for (AHealth* Each : All)
	{
		if (!Each) continue;
		Read += Each->Hp;
	}
	for (int32 I = 0; I < All.Num(); I++)
		if (IsValid(All[I])) Read += All[I]->Hp;
}
void ASeeker::Walks()
{
	for (AHealth* At = Target; At; At = At->Next) Read += At->Hp;
	AHealth* At = Target;
	while (IsValid(At))
	{
		Read += At->Hp;
		At = At->Next;
	}
}
void ASeeker::Finds()
{
	AHealth* Best = nullptr;
	for (AHealth* Each : Match::FindAll<AHealth>())
		if (!Best || Each->Hp < Best->Hp) Best = Each;
	if (Best) Best->Hurt(1);
}
void ASeeker::Helper()
{
	if (HasTarget()) Read = Target->Hp;
}
void ASeeker::TestedPlaces()
{
	if (!IsValid(Target) || !IsValid(Plain)) return;
	Target->SetActorLocation(Plain->GetActorLocation() + Target->GetActorForwardVector());
	Read = FVector::Dist(Target->GetActorLocation(), GetActorLocation());
	Target->Body->AddImpulse(FVector(0, 0, 100));
	if (AActor* Above = Target->GetAttachParentActor()) Read += Above->GetActorLocation().X;
}
void ASeeker::TestedChanges()
{
	AttachToActor(Plain, FAttachmentTransformRules::KeepWorldTransform);
	if (!IsValid(Target) || !Spare) return;
	Target->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	Visibility::Set(Target, Visibility::CreateGroup(FAudience::None()));
	Visibility::Set<UPurse>(Target, FAudience::None());
	Visibility::Reset<UPurse>(Target);
	Spare->Destroy();
}
void ASeeker::Looks() { bSees = IsValid(Target); }
void ASeeker::Acts()
{
	if (bSees) Read = Target->Hp;
}
void ASeeker::Filters()
{
	for (AHealth* Each : All.FilterByPredicate([](const AHealth* One) { return One && One->Hp > 0; })) Read += Each->Hp;
}
void ASeeker::Struck(const FTouched& Touch)
{
	Read = Touch.Other->GetActorLocation().X;
	if (AHealth* It = Cast<AHealth>(Touch.Other)) It->Hurt(1);
}
