#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Reads.generated.h"

USTRUCT()
struct FNoticed : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Times = 0;
};

USTRUCT()
struct FSight : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) float Far = 300;
};

// A SHOULD_PREDICT method, and all it calls, only reads the match
UCLASS()
class AReads : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() TMap<FPlayerID, int32> Hits;
	UPROPERTY() TObjectPtr<AReads> Other;
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() FTimerHandle Fuse;
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Sights;
	UPROPERTY() FName Kind;
	int32 Frames = 0;

	SHOULD_PREDICT() bool Counts(FPlayerID Player) { Count++; return true; }
	SHOULD_PREDICT() bool Adds(FPlayerID Player) { return Hits.FindOrAdd(Player) > 3; }
	SHOULD_PREDICT() bool Theirs(FPlayerID Player) { Other->Count = 3; return true; }
	SHOULD_PREDICT() bool Spawns(FPlayerID Player) { return Match::Spawn<AReads>(FVector::ZeroVector) != nullptr; }
	SHOULD_PREDICT() bool Destroys(FPlayerID Player) { Other->Destroy(); return true; }
	SHOULD_PREDICT() bool Sends(FPlayerID Player) { Match::Send(FNoticed{.Times = 1}); return true; }
	SHOULD_PREDICT() bool Commands(FPlayerID Player) { Buy(Player); return true; }
	SHOULD_PREDICT() bool Plays(FPlayerID Player) { Flash(); return true; }
	SHOULD_PREDICT() bool Rolls(FPlayerID Player) { return Match::RandRange(0, 9) > 4; }
	SHOULD_PREDICT() bool Logs(FPlayerID Player) { UE_LOG(LogTemp, Log, TEXT("asked")); return true; }
	SHOULD_PREDICT() bool Moves(FPlayerID Player) { SetActorLocation(FVector(1, 2, 3)); return true; }
	SHOULD_PREDICT() bool Attaches(FPlayerID Player) { AttachToActor(Other, FAttachmentTransformRules::KeepWorldTransform); return true; }
	SHOULD_PREDICT() bool Times(FPlayerID Player) { GetWorldTimerManager().SetTimer(Fuse, this, &AReads::Pop, 1.5f); return true; }
	SHOULD_PREDICT() bool Starts(FPlayerID Player) { Wait(); return true; }
	SHOULD_PREDICT() bool Ends(FPlayerID Player) { Match::Finish(); return true; }
	SHOULD_PREDICT() bool Opens(FPlayerID Player) { UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry")); return true; }
	SHOULD_PREDICT() bool Rows(FPlayerID Player) { return Sights->FindRow<FSight>(Kind, TEXT("sight"))->Far > 300; }
	SHOULD_PREDICT() bool Keys(FPlayerID Player) { return Input::IsKeyDown(EKeys::SpaceBar); }
	SHOULD_PREDICT() bool Looks(FPlayerID Player) { return Input::GetControlRotation().Yaw > 90; }

	// By what it calls: the match's line is named, and the plugin's own isn't
	SHOULD_PREDICT() bool Calls(FPlayerID Player) { return Through() > 3; }
	SHOULD_PREDICT() bool Walks(FPlayerID Player) { Movement->AddMovementInput(FVector::ForwardVector); return true; }
	SHOULD_PREDICT() virtual bool Overridden(FPlayerID Player) const { return Kind() > 1; }

	COMMAND(WithSender) void Buy(FPlayerID Sender) { Count++; }
	VIEW_CALL() UFUNCTION() void Flash() { Frames++; }
	void Pop() { Count++; }
	FMatchTask Wait() { co_await Match::NextTick(); Count++; }
	int32 Through() { return Hit(1); }
	int32 Hit(int32 By) { Count += By; return Count; }
	virtual int32 Kind() const { return 1; }
};

UCLASS()
class AMore : public AReads
{
	GENERATED_BODY()
public:
	virtual int32 Kind() const override { return Match::RandRange(0, 3); }
};
