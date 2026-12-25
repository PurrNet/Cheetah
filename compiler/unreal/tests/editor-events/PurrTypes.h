// Generated from the structs, enums and interfaces made in the editor by the Cheetah plugin. Do not edit: edit those.
// /Game/S_Aim.S_Aim
USTRUCT() struct FS_Aim_3c4d5e6f : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY() double Yaw = 45.0;
};
// /Game/S_Damage.S_Damage
USTRUCT() struct FS_Damage_1a2b3c4d : public FTableRowBase, public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 5;
	UPROPERTY() FString Why = TEXT("fell");
};
