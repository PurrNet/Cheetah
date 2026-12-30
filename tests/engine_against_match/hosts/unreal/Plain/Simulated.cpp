#include "Simulated.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PurrCharacterMovement.h"

void Plain::Hear(AActor* Actor, const FString& What, const void* Data)
{
	if (ASimulatedActor* Is = Cast<ASimulatedActor>(Actor)) Is->PlainHear(What, Data);
	else if (APlainCharacter* Walks = Cast<APlainCharacter>(Actor)) Walks->PlainHear(What, Data);
	if (What == TEXT("Tick") || What == TEXT("Spawned") || !Actor) return; // A component has its own
	TInlineComponentArray<USimulatedComponent*> Parts(Actor);
	for (USimulatedComponent* One : Parts) One->PlainHear(What, Data);
}

// The match's say nobody where it's scenery
AActor* Plain::Simulated(AActor* Other)
{
	return Cast<ASimulatedActor>(Other) || Cast<APlainCharacter>(Other) ? Other : nullptr;
}

// Event Hit comes of bodies whose Simulation Generates Hit Events is on, and an overlap where Generate Overlap Events is
void Plain::Listen(AActor* Actor, FName Broke)
{
	TInlineComponentArray<UPhysicsConstraintComponent*> Joints(Actor);
	for (UPhysicsConstraintComponent* One : Joints)
	{
		FScriptDelegate Call;
		Call.BindUFunction(Actor, Broke);
		One->OnConstraintBroken.Add(Call);
	}
	TInlineComponentArray<UPrimitiveComponent*> Parts(Actor);
	for (UPrimitiveComponent* One : Parts)
	{
		One->SetNotifyRigidBodyCollision(true);
		One->SetGenerateOverlapEvents(true);
	}
}

void Plain::Hit(AActor* Actor, UPrimitiveComponent* Mine, AActor* Other, const FHitResult& Hit, const FVector& Impulse)
{
	FHit Out;
	Out.Other = Plain::Simulated(Other);
	Out.ImpactPoint = Hit.ImpactPoint;
	Out.ImpactNormal = Hit.ImpactNormal;
	// The match says those of more than a meter a second, and this is what stopped it
	if (Mine && Mine->IsSimulatingPhysics() && Impulse.Size() < 100 * Mine->GetMass()) return;
	Hear(Actor, TEXT("Hit"), &Out);
}

void FPlainLate::ExecuteTick(float Seconds, ELevelTick Kind, ENamedThreads::Type Thread, const FGraphEventRef& Done)
{
	if (Of.IsValid() && !Of->IsActorBeingDestroyed()) Plain::Hear(Of.Get(), TEXT("Late"));
}

template <typename T>
static void Overlaps(AActor* Actor, AActor* Other, const TCHAR* What)
{
	T Out;
	Out.Other = Plain::Simulated(Other);
	Out.bSensor = true;
	Plain::Hear(Actor, What, &Out);
}

template <typename T>
static void Late(T* Actor, bool bRegister)
{
	if (bRegister)
	{
		Actor->Late.Of = Actor;
		Actor->Late.bCanEverTick = Actor->Late.bStartWithTickEnabled = true;
		Actor->Late.TickGroup = TG_PostPhysics;
		Actor->Late.RegisterTickFunction(Actor->GetLevel());
	}
	else if (Actor->Late.IsTickFunctionRegistered()) Actor->Late.UnRegisterTickFunction();
}

// A Blueprint's Simulated Tick is where its Event Tick is: before its latent nodes go on, which AActor::Tick has them do. The two
// bases do the same, and C++ has no way to say it once for UCLASSes
#define PLAIN_ACTOR(Class, Super) \
	void Class::PostInitializeComponents() { Super::PostInitializeComponents(); Plain::Listen(this, GET_FUNCTION_NAME_CHECKED(Class, PlainBroke)); PlainHear(TEXT("EarlySpawned"), nullptr); } \
	void Class::PlainBroke(int32 Which) { FConstraintBroken Out; Plain::Hear(this, TEXT("ConstraintBroken"), &Out); } \
	void Class::BeginPlay() { Super::BeginPlay(); OnSpawned(); PlainHear(TEXT("Spawned"), nullptr); } \
	void Class::EndPlay(const EEndPlayReason::Type Why) { if (Why == EEndPlayReason::Destroyed) { OnMatchDestroyed(); Plain::Hear(this, TEXT("Destroyed")); } Super::EndPlay(Why); } \
	void Class::Tick(float Seconds) { SimulatedTick(); Super::Tick(Seconds); PlainHear(TEXT("Tick"), nullptr); } \
	void Class::RegisterActorTickFunctions(bool bRegister) { Super::RegisterActorTickFunctions(bRegister); ::Late(this, bRegister); } \
	void Class::NotifyActorBeginOverlap(AActor* Other) { Super::NotifyActorBeginOverlap(Other); Overlaps<FTouched>(this, Other, TEXT("Touched")); } \
	void Class::NotifyActorEndOverlap(AActor* Other) { Super::NotifyActorEndOverlap(Other); Overlaps<FParted>(this, Other, TEXT("Parted")); } \
	void Class::NotifyHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, bool bSelfMoved, FVector At, FVector Normal, FVector Impulse, const FHitResult& Hit) \
	{ Super::NotifyHit(Mine, Other, Theirs, bSelfMoved, At, Normal, Impulse, Hit); Plain::Hit(this, Mine, Other, Hit, Impulse); }

PLAIN_ACTOR(ASimulatedActor, AActor)
PLAIN_ACTOR(APlainCharacter, ACharacter)

ASimulatedActor::ASimulatedActor()
{
	PrimaryActorTick.bCanEverTick = true;
}

APlainCharacter::APlainCharacter(const FObjectInitializer& With) : ACharacter(With.SetDefaultSubobjectClass<UPurrCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = false; // Nobody plays it
}

UCapsuleComponent* APlainCharacter::GetCapsule() const { return GetCapsuleComponent(); }

void APlainCharacter::Landed(const FHitResult& Hit)
{
	FLanded Out;
	Out.Speed = -GetCharacterMovement()->Velocity.Z;
	ACharacter::Landed(Hit);
	Plain::Hear(this, TEXT("Landed"), &Out);
}

void USimulatedComponent::BeginPlay()
{
	Super::BeginPlay();
	OnSpawned();
	PlainHear(TEXT("Spawned"), nullptr);
}

void USimulatedComponent::TickComponent(float Seconds, ELevelTick Kind, FActorComponentTickFunction* By)
{
	SimulatedTick();
	Super::TickComponent(Seconds, Kind, By);
	PlainHear(TEXT("Tick"), nullptr);
}
