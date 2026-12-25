#pragma once
#include "Simulated.h"

// Unreal's own replication, by habit
UCLASS()
class ANetworked : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(Replicated) int32 Hp = 3;
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Ammo) int32 Ammo = 6;
	UPROPERTY(meta = (ToolTip = "Replicated")) int32 Shots = 0;

	UFUNCTION() void OnRep_Ammo();
	UFUNCTION(Server, Reliable) void ServerFire(FVector At);
	UFUNCTION(Client, Unreliable) void ClientShake(float Strength);
	UFUNCTION(NetMulticast, Reliable) void MulticastBoom();
	UFUNCTION(BlueprintCallable, Category = "Server") void Reload();

	SIMULATE() void Move() { Shots++; }
};
