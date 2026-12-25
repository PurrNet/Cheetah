#pragma once

#include "CoreMinimal.h"
#include "MatchAuthenticator.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "Guard.generated.h"

/** Lets in who says its word, which only the Blueprint of it that the project's settings name has. */
UCLASS(Blueprintable)
class PURRPACK_API UPackedGuard : public UMatchAuthenticator
{
	GENERATED_BODY()
public:
	virtual void GetClientPayload_Implementation() override;
	virtual void ValidateClientPayload_Implementation(const FString& Payload, FJoiningPlayer Player) override;

	UPROPERTY(EditAnywhere) FString Word;
};

/** $PURR_PACK_JOIN is a dedicated server's port: joins it with a wrong word and then the right one, says what came of each, and ends the program. */
UCLASS()
class PURRPACK_API UPackedJoin : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static int32 Port();
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	FString Says;

private:
	UFUNCTION() void Hear(EPurrDisconnectReason Reason, const FString& Message);
	bool Go(float);
	void Join(const TCHAR* Word);

	double Began = 0;
};
