// What a Blueprint that uses a struct and an enum made in the editor is written as, and those themselves (PurrTypes.h):
UCLASS() class BP_Chest_5a6b7c8d : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FS_Item_1a2b3c4d Held;
	UPROPERTY() FS_Pack_2a3b4c5d Pack;
	UPROPERTY() EE_Element_0a1b2c3d Now;
	static inline const TStateMachine<BP_Chest_5a6b7c8d, EE_Element_0a1b2c3d> Glow = TStateMachine(&ThisClass::Now).State(EE_Element_0a1b2c3d::NewEnumerator3, nullptr, &ThisClass::Glow_Lit);
	void Glow_Lit()
	{
		UE_LOG(LogTemp, Display, TEXT("%lld: lit"), Match::Tick());
	}
	SIMULATE() void SimulatedTick()
	{
		Glow.Run(this);
		if (Match::Tick() != 1) return;
		UE_LOG(LogTemp, Display, TEXT("starts as %s %d %d, %.1f"), *(Held).Label, (Held).Damage, static_cast<int32>((Held).Element), (Held).Offset.Z);
		FS_Item_1a2b3c4d Made = FS_Item_1a2b3c4d{.Label = TEXT("Sword"), .Element = EE_Element_0a1b2c3d::NewEnumerator3};
		Held = Made;
		Pack.Items.Add(FS_Item_1a2b3c4d{});
		Pack.Items.Add(Held);
		Now = (Held).Element;
		UE_LOG(LogTemp, Display, TEXT("now %s %d, in it %d at %d, %d coins, worn %s %d, %d slots"), *(Held).Label, (Held).Damage, Pack.Items.Num(), Pack.Items.Find(Made), Pack.Counts.FindRef(TEXT("coin")),
			*(Pack.Worn).Label, (Pack.Worn).Damage, Pack.Slots.Num());
		FS_Item_1a2b3c4d Picked = (Now == EE_Element_0a1b2c3d::NewEnumerator0 ? Held : FS_Item_1a2b3c4d());
		UE_LOG(LogTemp, Display, TEXT("picked %s"), *Picked.Label);
		TArray<FS_Pack_2a3b4c5d> Packs = TArray<FS_Pack_2a3b4c5d>{FS_Pack_2a3b4c5d(), Pack};
		UE_LOG(LogTemp, Display, TEXT("packed at %d"), Packs.Find(Pack));
		FName Known = EE_Element_0a1b2c3d_Name(Now);
		UE_LOG(LogTemp, Display, TEXT("called %s, %s"), *EE_Element_0a1b2c3d_Text(Now), *Known.ToString());
	}
};
