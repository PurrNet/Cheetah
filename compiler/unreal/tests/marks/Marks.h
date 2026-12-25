#pragma once
#include "Simulated.h"

USTRUCT() struct FPing : public FMatchEvent { GENERATED_BODY() UPROPERTY() int32 N = 0; };
USTRUCT() struct FOther { GENERATED_BODY() UPROPERTY() FText Who; UPROPERTY() TMap<float, int32> All; };

UCLASS()
class AMarks : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FOther Other;
	UPROPERTY() UStaticMesh* Mesh;
	UPROPERTY() TArray<UStaticMesh*> Meshes;
	SIMULATE() void Takes(float DeltaSeconds) { }
	SIMULATE() int32 Returns() { return 1; }
	SIMULATE() void Looks() { Mesh = nullptr; }
	SIMULATE(After = Nobody) void Ordered() { }
	ON(Pong) void Nothing() { }
	ON(Ping) void Mistaken(int32 N) { }
	ON(Spawned) void Started(int32 N) { }
	ON(PlayerJoined) void Joined(int32 Who) { }
	ON(Ping, Local, After = Ordered) UFUNCTION() void Late() { }
	ON(Spawned, Local) UFUNCTION() void Show() { }
	ON(Ping, Local) void Plain(const FPing& P) { }
	ON(Pong, Local, Verified) UFUNCTION() void Nobody() { }
	ON(Ping, Local) UFUNCTION() void Given(int32 N) { }
	COMMAND(WithSender) void Sent(int32 Who) { }
	SIMULATE() void Alone() { Super::Alone(); }
	COMMAND() void Anyone(int32 By) { }
	SIMULATE(After = Stages::Render) void Drawn() { }
	ON(Ping, After = Stages::Tick) void Staged(const FPing& P) { }
	ON(PlayerJoined) void Back(FPlayerID Who, int32 Before) { }
	ON(PlayerLeft) void Gone(FPlayerID Who, bool bRejoined) { }
	ON(PlayerJoined, Local) UFUNCTION() void Greets(FPlayerID Who, int32 Before) { }
};
