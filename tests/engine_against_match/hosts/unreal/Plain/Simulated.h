#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Simulated.generated.h"

/*
 * The engine's project has this in the place of the plugin: the names that simulated code is written with, each the call of
 * Unreal's own that a game without Cheetah makes. Nothing here works anything out. What isn't here, a case can't use: it has
 * no counterpart in plain Unreal to be held to.
 *
 * Who is called when is Unreal's as well. hosts/unreal.mjs writes beside each class's GENERATED_BODY() which of its methods
 * its marks name, and Hear calls them: SIMULATE() from Tick, ON(Spawned) from BeginPlay, ON(Touched) from an overlap.
 */
#define SIMULATE(...)
#define ON(...)

namespace Plain
{
	inline UWorld* In = nullptr; // Which is played

	/** What an Actor hears, on the classes of the simulated Actors below. */
	void Hear(AActor* Actor, const FString& What, const void* Data = nullptr);
	void Listen(AActor* Actor, FName Broke);
	AActor* Simulated(AActor* Other);
	void Hit(AActor* Actor, UPrimitiveComponent* Mine, AActor* Other, const FHitResult& Hit, const FVector& Impulse);
}

USTRUCT()
struct FMatchEvent
{
	GENERATED_BODY()
};

USTRUCT(BlueprintType)
struct FTouched : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Other;
	UPROPERTY() bool bSensor = false;
};

USTRUCT(BlueprintType)
struct FParted : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Other;
	UPROPERTY() bool bSensor = false;
};

USTRUCT(BlueprintType)
struct FHit : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Other;
	UPROPERTY() FVector ImpactPoint = FVector::ZeroVector;
	UPROPERTY() FVector ImpactNormal = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct FConstraintBroken : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AActor> Other;
};

/** Ticks once the physics has moved everything: what SIMULATE(After = Stages::Physics) is in a tick group of Unreal's. */
USTRUCT()
struct FPlainLate : public FTickFunction
{
	GENERATED_BODY()
	TWeakObjectPtr<AActor> Of;
	virtual void ExecuteTick(float Seconds, ELevelTick Kind, ENamedThreads::Type Thread, const FGraphEventRef& Done) override;
	virtual FString DiagnosticMessage() override { return TEXT("FPlainLate"); }
};
template <>
struct TStructOpsTypeTraits<FPlainLate> : public TStructOpsTypeTraitsBase2<FPlainLate>
{
	enum { WithCopy = false };
};

UCLASS()
class ASimulatedActor : public AActor
{
	GENERATED_BODY()

public:
	ASimulatedActor();
	virtual void PlainHear(const FString& What, const void* Data) {}
	template <typename T>
	void Send(const T& Event) { Plain::Hear(this, T::StaticStruct()->GetName(), &Event); }

	UFUNCTION(BlueprintImplementableEvent) void SimulatedTick();
	UFUNCTION(BlueprintImplementableEvent) void OnSpawned();
	UFUNCTION(BlueprintImplementableEvent) void OnMatchDestroyed();
	UFUNCTION() void PlainBroke(int32 Which);

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float Seconds) override;
	virtual void RegisterActorTickFunctions(bool bRegister) override;
	virtual void NotifyActorBeginOverlap(AActor* Other) override;
	virtual void NotifyActorEndOverlap(AActor* Other) override;
	virtual void NotifyHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, bool bSelfMoved, FVector At, FVector Normal, FVector Impulse, const FHitResult& Hit) override;

	UPROPERTY() FPlainLate Late;
};

/** One with a character's movement, which Unreal has on its Character alone. hosts/unreal.mjs derives those from this. */
UCLASS()
class APlainCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APlainCharacter(const FObjectInitializer& With = FObjectInitializer::Get());
	virtual void PlainHear(const FString& What, const void* Data) {}
	template <typename T>
	void Send(const T& Event) { Plain::Hear(this, T::StaticStruct()->GetName(), &Event); }

	UFUNCTION(BlueprintImplementableEvent) void SimulatedTick();
	UFUNCTION(BlueprintImplementableEvent) void OnSpawned();
	UFUNCTION(BlueprintImplementableEvent) void OnMatchDestroyed();
	UFUNCTION() void PlainBroke(int32 Which);

	/** Its capsule, its movement and its body are the Character's own, by whatever name the class gives them. */
	template <typename T>
	T* CreateDefaultSubobject(FName Name)
	{
		if constexpr (std::is_same_v<T, UCapsuleComponent>) return GetCapsule();
		else if constexpr (std::is_base_of_v<UCharacterMovementComponent, T>) return CastChecked<T>(GetMovementComponent());
		else if constexpr (std::is_same_v<T, USkeletalMeshComponent>) return GetMesh();
		else return ACharacter::CreateDefaultSubobject<T>(Name);
	}
	UCapsuleComponent* GetCapsule() const;

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float Seconds) override;
	virtual void RegisterActorTickFunctions(bool bRegister) override;
	virtual void NotifyActorBeginOverlap(AActor* Other) override;
	virtual void NotifyActorEndOverlap(AActor* Other) override;
	virtual void NotifyHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, bool bSelfMoved, FVector At, FVector Normal, FVector Impulse, const FHitResult& Hit) override;
	virtual void Landed(const FHitResult& Hit) override;

	UPROPERTY() FPlainLate Late;
};

UCLASS(Blueprintable)
class USimulatedComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USimulatedComponent() { PrimaryComponentTick.bCanEverTick = true; }
	virtual void PlainHear(const FString& What, const void* Data) {}

	UFUNCTION(BlueprintImplementableEvent) void SimulatedTick();
	UFUNCTION(BlueprintImplementableEvent) void OnSpawned();
	UFUNCTION(BlueprintImplementableEvent) void OnMatchDestroyed();

	virtual void BeginPlay() override;
	virtual void TickComponent(float Seconds, ELevelTick Kind, FActorComponentTickFunction* By) override;
};

/** Who a trace passes by. */
struct FActorsToIgnore
{
	TArray<const AActor*> All;
	FActorsToIgnore() {}
	FActorsToIgnore(TYPE_OF_NULLPTR) {}
	FActorsToIgnore(const AActor* Actor) { if (Actor) All.Add(Actor); }
	FActorsToIgnore(std::initializer_list<const AActor*> Actors) : All(Actors) {}
	template <typename T> FActorsToIgnore(const TObjectPtr<T>& Actor) : FActorsToIgnore(static_cast<const AActor*>(Actor.Get())) {}
	template <typename T> FActorsToIgnore(const TArray<T>& Actors) { for (const T& One : Actors) All.Add(One); }
	operator FCollisionQueryParams() const
	{
		FCollisionQueryParams Out(NAME_None, false);
		Out.AddIgnoredActors(All);
		return Out;
	}
};

namespace Match
{
	inline float DeltaTime() { return Plain::In->GetDeltaSeconds(); }
	inline float Time() { return Plain::In->GetTimeSeconds(); }
	inline float GravityZ() { return Plain::In->GetGravityZ(); }

#define PLAIN_TRACES(Shape, More, Take, Turn, Is) \
	inline bool Shape##Trace(FHitResult& Hit, const FVector& Start, const FVector& End More, const FActorsToIgnore& Ignore = nullptr, ECollisionChannel Channel = ECC_Visibility) \
	{ return Plain::In->SweepSingleByChannel(Hit, Start, End, Turn, Channel, Is, Ignore); } \
	inline bool Shape##TraceMulti(TArray<FHitResult>& Hits, const FVector& Start, const FVector& End More, const FActorsToIgnore& Ignore = nullptr, ECollisionChannel Channel = ECC_Visibility) \
	{ return Plain::In->SweepMultiByChannel(Hits, Start, End, Turn, Channel, Is, Ignore); } \
	inline bool Shape##TraceForObjects(FHitResult& Hit, const FVector& Start, const FVector& End More, const FCollisionObjectQueryParams& Objects, const FActorsToIgnore& Ignore = nullptr) \
	{ return Plain::In->SweepSingleByObjectType(Hit, Start, End, Turn, Objects, Is, Ignore); } \
	inline bool Shape##TraceMultiForObjects(TArray<FHitResult>& Hits, const FVector& Start, const FVector& End More, const FCollisionObjectQueryParams& Objects, const FActorsToIgnore& Ignore = nullptr) \
	{ return Plain::In->SweepMultiByObjectType(Hits, Start, End, Turn, Objects, Is, Ignore); }
#define PLAIN_AND ,
	PLAIN_TRACES(Line, , , FQuat::Identity, FCollisionShape())
	PLAIN_TRACES(Sphere, PLAIN_AND float Radius, , FQuat::Identity, FCollisionShape::MakeSphere(Radius))
	PLAIN_TRACES(Box, PLAIN_AND const FVector& HalfSize PLAIN_AND const FRotator& Orientation, , Orientation.Quaternion(), FCollisionShape::MakeBox(HalfSize))
	PLAIN_TRACES(Capsule, PLAIN_AND float Radius PLAIN_AND float HalfHeight, , FQuat::Identity, FCollisionShape::MakeCapsule(Radius, HalfHeight))
#undef PLAIN_AND
#undef PLAIN_TRACES

	/** As the nodes of the same name (Sphere Overlap Actors), of every kind of object. */
	template <typename T>
	bool OverlapActors(TArray<T>& Found, const FVector& Location, const FCollisionShape& Shape, const FActorsToIgnore& Ignore)
	{
		TArray<FOverlapResult> All;
		Plain::In->OverlapMultiByObjectType(All, Location, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Shape, Ignore);
		Found.Reset();
		for (const FOverlapResult& One : All)
			if (auto* Of = Cast<std::remove_pointer_t<decltype(ToRawPtr(DeclVal<T&>()))>>(One.GetActor())) Found.AddUnique(Of);
		return Found.Num() > 0;
	}
	template <typename T>
	bool SphereOverlapActors(TArray<T>& Found, const FVector& Location, float Radius, const FActorsToIgnore& Ignore = nullptr) { return OverlapActors(Found, Location, FCollisionShape::MakeSphere(Radius), Ignore); }
	template <typename T>
	bool BoxOverlapActors(TArray<T>& Found, const FVector& Location, const FVector& Extent, const FActorsToIgnore& Ignore = nullptr) { return OverlapActors(Found, Location, FCollisionShape::MakeBox(Extent), Ignore); }
	template <typename T>
	bool CapsuleOverlapActors(TArray<T>& Found, const FVector& Location, float Radius, float HalfHeight, const FActorsToIgnore& Ignore = nullptr) { return OverlapActors(Found, Location, FCollisionShape::MakeCapsule(Radius, HalfHeight), Ignore); }

	template <typename T>
	T* Spawn(UClass* Class, const FTransform& Place)
	{
		FActorSpawnParameters How;
		How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return Plain::In->SpawnActor<T>(Class, Place, How);
	}
	template <typename T> T* Spawn(const FTransform& Place) { return Spawn<T>(T::StaticClass(), Place); }
	template <typename T> T* Spawn(const FVector& Location) { return Spawn<T>(FTransform(Location)); }
	template <typename T> T* Spawn(const FVector& Location, const FQuat& Rotation) { return Spawn<T>(FTransform(Rotation, Location)); }
	template <typename T> T* Spawn(const FVector& Location, const FRotator& Rotation) { return Spawn<T>(FTransform(Rotation, Location)); }
	template <typename T> T* Spawn(const TSubclassOf<T>& Class, const FVector& Location) { return Class ? Spawn<T>(*Class, FTransform(Location)) : nullptr; }
	template <typename T> T* Spawn(const TSubclassOf<T>& Class, const FVector& Location, const FRotator& Rotation) { return Class ? Spawn<T>(*Class, FTransform(Rotation, Location)) : nullptr; }

	template <typename T>
	TArray<T*> FindAll()
	{
		TArray<T*> Out;
		for (TActorIterator<T> One(Plain::In); One; ++One) Out.Add(*One);
		return Out;
	}
}
