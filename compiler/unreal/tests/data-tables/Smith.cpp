#include "Smith.h"

#include "Kismet/DataTableFunctionLibrary.h"

FString FWeaponRow::Said() const
{
	return FString::Printf(TEXT("%s does %d"), *Label, Damage);
}

void ASmith::Think()
{
	if (Match::Tick() != 2) return;
	Work();
	for (const FString& Line : Said) UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void ASmith::Work()
{
	Finds();
	Goes();
	Keeps();
}

void ASmith::Take(FPlayerID Sender, FDataTableRowHandle Weapon, UDataTable* From)
{
	const FWeaponRow* Row = Weapon.GetRow<FWeaponRow>(TEXT("Take"));
	Said.Add(FString::Printf(TEXT("took %s, %d of its own, %s"), Row ? *Row->Label : TEXT("nothing"), Weapon.DataTable == Weapons, *GetNameSafe(From)));
}

// A row by its name, whatever its case, and what says that there is none
void ASmith::Finds()
{
	const FWeaponRow* Rifle = Weapons->FindRow<FWeaponRow>(TEXT("rifle"), TEXT("Work"));
	if (Rifle) Said.Add(FString::Printf(TEXT("%s, %d hands, %d and %d at level 1, %d at most"), *Rifle->Label, Rifle->Hands == EHands::Two ? 2 : 1, Rifle->Damage, Rifle->At(1), Rifle->Most));
	const FName Asked = *FString::Printf(TEXT("Gun%d"), Known.Num());
	if (!Weapons->FindRow<FWeaponRow>(Asked, FString::Printf(TEXT("smith %d"), Known.Num()))) Said.Add(TEXT("no gun"));
	const FWeaponRow* None = Weapons->FindRow<FWeaponRow>(TEXT("Spoon"), TEXT(""), false);
	Said.Add(FString::Printf(TEXT("spoon %d, sword %d"), None != nullptr, UDataTableFunctionLibrary::DoesDataTableRowExist(Weapons, TEXT("Sword"))));
	// A handle, whose row names another's
	if (const FWeaponRow* Row = First.GetRow<FWeaponRow>(TEXT("Work")))
	{
		const FWeaponRow* Next = Row->Next.GetRow<FWeaponRow>(TEXT("Next"));
		Said.Add(FString::Printf(TEXT("%s, then %s, then %d"), *Row->Said(), Next ? *Next->Said() : TEXT("nothing"), Next && !Next->Next.IsNull()));
	}
	// As a base of what the table's rows are, and as what they aren't
	const FWeaponRow* Long = Bows->FindRow<FWeaponRow>(TEXT("Long"), TEXT("Work"));
	const FBowRow* Bow = Bows->FindRow<FBowRow>(TEXT("Long"), TEXT("Work"));
	Said.Add(FString::Printf(TEXT("%s; %.2f; %d"), *Long->Said(), Bow->Draw, Weapons->FindRow<FBowRow>(TEXT("Rifle"), TEXT("Work")) == nullptr));
	Said.Add(FString::Printf(TEXT("%d waves"), Stages->FindRow<FStageRow>(TEXT("Cave"), TEXT("Work"))->Waves));
}

const FWeaponRow* ASmith::Best() const
{
	const FWeaponRow* Most = nullptr;
	TArray<FWeaponRow*> All;
	Weapons->GetAllRows<FWeaponRow>(TEXT("Best"), All);
	Bows->GetAllRows(TEXT("Best"), All);
	for (const FWeaponRow* One : All)
	{
		if (!Most || One->Damage > Most->Damage) Most = One;
	}
	return Most;
}

// Every row, in the table's order
void ASmith::Goes()
{
	Said.Add(FString::Printf(TEXT("best %s"), *Best()->Said()));
	int32 Sum = 0;
	Weapons->ForeachRow<FWeaponRow>(TEXT("Goes"), [&](const FName& Name, const FWeaponRow& Row)
	{
		if (Row.Hands == EHands::One) return;
		Sum += Row.At(0);
		Said.Add(FString::Printf(TEXT("%s is %s"), *Name.ToString(), *Row.Said()));
	});
	for (const FName& Name : Weapons->GetRowNames()) Known.Add(Name);
	TArray<FName> Names;
	UDataTableFunctionLibrary::GetDataTableRowNames(Bows, Names);
	Said.Add(FString::Printf(TEXT("sum %d, %d known, the last %s, %d bows"), Sum, Known.Num(), *Known.Last().ToString(), Names.Num()));
}

// One whole: a value of the Actor's own, changed, and beside the table's
void ASmith::Keeps()
{
	const FWeaponRow* Row = Weapons->FindRow<FWeaponRow>(TEXT("Sword"), TEXT("Keeps"));
	const FWeaponRow& Named = *Row;
	Held = *Row;
	Held.Damage += 3;
	FWeaponRow Copy = Named;
	Copy.Levels.Add(9);
	Said.Add(FString::Printf(TEXT("held %d of %d, %d levels and %d, hits %d and %d; %s"), Held.Damage, Named.Damage, Copy.Levels.Num(), Named.Levels.Num(), Hits(Held, 0), Hits(*Row, 0), *Held.Said()));
	const FDataTableRowHandle Same = First;
	Said.Add(FString::Printf(TEXT("same %d, none %d"), Same == First, FDataTableRowHandle().IsNull()));
}
