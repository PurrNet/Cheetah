#pragma once

#include "CoreMinimal.h"
#include "PurrMatch.h"
#include "Simulated.h"
#include "data-assets/Armory.h"
#include "PurrPacketsTest.generated.h"

/** What each machine of a test's match tells the others. The native bridge sends the same (unreal/native/tests/bridge.c). */
USTRUCT(BlueprintType)
struct FRemark : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) int32 Number = 0;
	UPROPERTY(BlueprintReadWrite) FString Words;
};

UENUM()
enum class ETune : uint8 { Quiet, Loud };

USTRUCT()
struct FReed
{
	GENERATED_BODY()

	UPROPERTY() TArray<FName> Names;
	UPROPERTY() FVector2D At = FVector2D::ZeroVector;
};

/** One of each thing a packet holds. */
USTRUCT(BlueprintType)
struct FWave : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() uint16 Sequence = 0;
	UPROPERTY() TArray<uint8> Data;
	UPROPERTY() bool bOn = false;
	UPROPERTY() uint8 bFirst : 1;
	UPROPERTY() uint8 bSecond : 1;
	UPROPERTY() int8 Small = 0;
	UPROPERTY() int64 Large = 0;
	UPROPERTY() uint32 Whole = 0;
	UPROPERTY() float Half = 0;
	UPROPERTY() double Exact = 0;
	UPROPERTY() ETune Tune = ETune::Quiet;
	UPROPERTY() FString Words;
	UPROPERTY() FName Name;
	UPROPERTY() FVector Place = FVector::ZeroVector;
	UPROPERTY() FVector4 Four = FVector4(0, 0, 0, 0);
	UPROPERTY() FQuat Turn = FQuat::Identity;
	UPROPERTY() FRotator Way = FRotator::ZeroRotator;
	UPROPERTY() FColor Color = FColor(0, 0, 0, 0);
	UPROPERTY() FPlayerID Who;
	UPROPERTY() TArray<FReed> Reeds;
	UPROPERTY() TSet<int32> Seen;
	UPROPERTY() TMap<FName, FReed> ByName;
	UPROPERTY() TOptional<float> Maybe;
	UPROPERTY() TOptional<FString> Never;
	UPROPERTY() int32 Fixed[3] = {};
	UPROPERTY(NotReplicated) int32 Left = 0;
	UPROPERTY(Transient) TArray<FString> Out;

	FWave() : bFirst(false), bSecond(false) {}
};

/** ...and what points at the match's own. */
USTRUCT(BlueprintType)
struct FPointing : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ASimulatedActor> Actor;
	UPROPERTY() TWeakObjectPtr<ASimulatedActor> Weak;
	UPROPERTY() TArray<TObjectPtr<ASimulatedActor>> Several;
};

/** ...and at the project's data assets (PurrAssetsTest.cpp). */
USTRUCT(BlueprintType)
struct FOffer : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UArmoryItem> Item;
	UPROPERTY() TArray<TObjectPtr<UArmoryItem>> Others;
};

USTRUCT()
struct FHollow
{
	GENERATED_BODY()

	int32 Unseen = 0;
};

// What no packet holds, and one that has a field of it
USTRUCT(BlueprintType)
struct FSpoken : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() int32 Number = 0;
	UPROPERTY() TArray<FText> Words;
};

USTRUCT(BlueprintType)
struct FHolding : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() FHollow Nothing;
};

USTRUCT(BlueprintType)
struct FPicture : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<class UTexture2D> Of;
};

UCLASS()
class UPacketEars : public UObject
{
	GENERATED_BODY()

public:
	void Heard(FPlayerID Sender, const FRemark& Note) { Notes.Emplace(Sender, Note); }
	void HeardWave(FPlayerID Sender, const FWave& Wave) { Waves.Emplace(Sender, Wave); }

	TArray<TPair<FPlayerID, FRemark>> Notes;
	TArray<TPair<FPlayerID, FWave>> Waves;
};

/**
 * This machine and the one other in its match tell each other what they hear, in C++ and in a Blueprint. Whole: the other
 * is an Unreal too, which sends one of each thing a packet holds.
 */
void CheckPacketsBetween(UPurrMatch* Match, UWorld* World, bool bWhole);

/** That a struct is a packet's, and comes back from its bytes as it is. */
void CheckPacketHolds(UPurrMatch* Match, const UScriptStruct& Struct, const void* Value, const TCHAR* What);
