// Generated from the structs and enums made in the editor by the Cheetah plugin. Do not edit: edit those.
// /Game/E_Element.E_Element
UENUM() enum class EE_Element_0a1b2c3d : uint8 { NewEnumerator0 = 0, NewEnumerator1 = 1, NewEnumerator3 = 2 };
// /Game/S_Item.S_Item
USTRUCT() struct FS_Item_1a2b3c4d : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY() FString Label = TEXT("Fist");
	UPROPERTY() int32 Damage = 5;
	UPROPERTY() EE_Element_0a1b2c3d Element = EE_Element_0a1b2c3d::NewEnumerator1;
	UPROPERTY() FUnrealOnly Icon;
	UPROPERTY() FLinearColor Tint;
	UPROPERTY() FVector Offset = FVector(1.0, 0.0, 2.5);
};
// /Game/S_Pack.S_Pack
USTRUCT() struct FS_Pack_2a3b4c5d : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY() TArray<FS_Item_1a2b3c4d> Items;
	UPROPERTY() TMap<FName, int32> Counts = TMap<FName, int32>{{TEXT("Coin"), 3}};
	UPROPERTY() FS_Item_1a2b3c4d Worn = FS_Item_1a2b3c4d{.Label = TEXT("Cap"), .Damage = 0};
	UPROPERTY() TArray<int32> Slots = TArray<int32>{1, 2};
};
FString EE_Element_0a1b2c3d_Text(EE_Element_0a1b2c3d Is)
{
	switch (Is)
	{
	case EE_Element_0a1b2c3d::NewEnumerator0: return TEXT("Fire");
	case EE_Element_0a1b2c3d::NewEnumerator1: return TEXT("Frost");
	case EE_Element_0a1b2c3d::NewEnumerator3: return TEXT("Storm");
	}
	return FString();
}
FName EE_Element_0a1b2c3d_Name(EE_Element_0a1b2c3d Is)
{
	switch (Is)
	{
	case EE_Element_0a1b2c3d::NewEnumerator0: return TEXT("E_Element::NewEnumerator0");
	case EE_Element_0a1b2c3d::NewEnumerator1: return TEXT("E_Element::NewEnumerator1");
	case EE_Element_0a1b2c3d::NewEnumerator3: return TEXT("E_Element::NewEnumerator3");
	}
	return NAME_None;
}
