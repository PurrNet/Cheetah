// What a Blueprint that sends, hears and is steered by Structures made in the editor is written as, and those themselves
// (PurrTypes.h):
UCLASS() class BP_Knight_5a6b7c8d : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hurt = 0;
	ON(S_Damage_1a2b3c4d) void OnS_Damage_00000001(const FS_Damage_1a2b3c4d& Event)
	{
		Hurt = (Hurt + (Event).Amount);
		UE_LOG(LogTemp, Display, TEXT("%d: %s, %d"), (Event).Amount, *(Event).Why, Hurt);
	}
	ON(S_Damage_1a2b3c4d, Local) UFUNCTION() void OnS_Damage_00000002(const FS_Damage_1a2b3c4d& Event);
	SIMULATE() void OnS_Aim_00000003(const FS_Aim_3c4d5e6f& Input)
	{
		if (Match::Tick() == 1) UE_LOG(LogTemp, Display, TEXT("aims at %.0f"), (Input).Yaw);
		if (Match::Tick() == 2) this->Send(FS_Damage_1a2b3c4d{.Amount = 7, .Why = TEXT("sword")});
		if (Match::Tick() == 3) this->Send(FS_Damage_1a2b3c4d());
	}
};
