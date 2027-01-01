#include "PurrProbe.h"

#include "Algo/AnyOf.h"
#include "AnimGraphNode_Base.h"
#include "AnimStateNodeBase.h"
#include "EditorCategoryUtils.h"
#include "Engine/World.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrTestCheck.h"

namespace
{
	// A struct that Details show as one
	bool IsWhole(const UScriptStruct* Is)
	{
		static const TSet<FName> All = { NAME_Vector, NAME_Rotator, NAME_Quat, NAME_Vector2D, NAME_Vector4, NAME_LinearColor, NAME_Color, NAME_Transform, NAME_IntPoint, NAME_IntVector, TEXT("SoftObjectPath"), TEXT("Guid"), TEXT("GameplayTagContainer"), TEXT("MemberReference") };
		return All.Contains(Is->GetFName());
	}

	FString Text(const FProperty* Its, const void* At)
	{
		FString Out;
		Its->ExportText_Direct(Out, At, At, nullptr, PPF_None);
		return Out;
	}

	const UEnum* EnumOf(const FProperty* Its)
	{
		const FEnumProperty* const Enum = CastField<FEnumProperty>(Its);
		const FNumericProperty* const Number = CastField<FNumericProperty>(Its);
		return Enum ? Enum->GetEnum() : Number ? Number->GetIntPropertyEnum() : nullptr;
	}

	void Change(UObject* Of, FProperty* Member, FProperty* Leaf, TFunctionRef<void()> Do)
	{
		Of->PreEditChange(Member);
		Do();
		FPropertyChangedEvent Event(Leaf, EPropertyChangeType::ValueSet);
		Event.SetActiveMemberProperty(Member);
		Of->PostEditChangeProperty(Event);
	}

	// A node's wires, what its pins have with none, and what it plays: some settings change others, or make a node's pins anew
	struct FWires
	{
		struct FPin
		{
			FName Name;
			EEdGraphPinDirection Goes;
			FString Is;
			TArray<UEdGraphPin*> To;
		};
		UEdGraphNode* Node;
		TArray<FPin> Pins;
		const FProperty* Member;
		void* Had = nullptr;

		FWires(UObject* Of, const FProperty* InMember) : Node(Cast<UEdGraphNode>(Of)), Member(InMember)
		{
			if (!Node) return;
			for (const UEdGraphPin* One : Node->Pins) Pins.Add({ One->PinName, One->Direction, One->DefaultValue, One->LinkedTo });
			Had = Member->AllocateAndInitializeValue();
			Member->CopyCompleteValue(Had, Member->ContainerPtrToValuePtr<void>(Node));
		}

		~FWires()
		{
			if (Had) Member->DestroyAndFreeValue(Had);
		}

		UE_NONCOPYABLE(FWires);

		void Back() const
		{
			void* const Has = Had ? Member->ContainerPtrToValuePtr<void>(Node) : nullptr;
			if (Has && !Member->Identical(Has, Had)) Member->CopyCompleteValue(Has, Had); // (Which would put its lists elsewhere)
			for (const FPin& One : Pins)
			{
				UEdGraphPin* Is = Node->FindPin(One.Name, One.Goes);
				if (!Is) continue;
				Is->DefaultValue = One.Is;
				for (UEdGraphPin* To : One.To)
				{
					if (!Is->LinkedTo.Contains(To)) Is->MakeLinkTo(To);
				}
			}
		}
	};

	// What else an object has: Unreal changes some of its settings as another is
	struct FRest
	{
		UObject* Of;
		TArray<TPair<const FProperty*, void*>> All;

		FRest(UObject* InOf, const FProperty* But) : Of(InOf)
		{
			for (TFieldIterator<FProperty> It(Of->IsA<UEdGraphNode>() ? nullptr : Of->GetClass()); It; ++It)
			{
				if (*It == But || !It->HasAnyPropertyFlags(CPF_Edit) || It->HasAnyPropertyFlags(CPF_Transient | CPF_InstancedReference | CPF_ContainsInstancedReference) || It->IsA<FArrayProperty>()) continue;
				All.Emplace(*It, It->AllocateAndInitializeValue());
				It->CopyCompleteValue(All.Last().Value, It->ContainerPtrToValuePtr<void>(Of));
			}
		}

		~FRest()
		{
			for (const TPair<const FProperty*, void*>& One : All) One.Key->DestroyAndFreeValue(One.Value);
		}

		UE_NONCOPYABLE(FRest);

		void Back() const
		{
			for (const TPair<const FProperty*, void*>& One : All)
			{
				void* const Has = One.Key->ContainerPtrToValuePtr<void>(Of);
				if (!One.Key->Identical(Has, One.Value)) One.Key->CopyCompleteValue(Has, One.Value);
			}
		}
	};

	// Details' categories that are about looks, or about no more than a name
	const TCHAR* const Looks[] = { TEXT("Rendering"), TEXT("Lighting"), TEXT("HLOD"), TEXT("Mobile"), TEXT("TextureStreaming"), TEXT("VirtualTexture"), TEXT("RayTracing"), TEXT("PathTracing"), TEXT("Path Tracing"), TEXT("Tags"), TEXT("AssetUserData"), TEXT("LOD"), TEXT("Cooking"), TEXT("MaterialParameters"),
		TEXT("ComponentReplication"), TEXT("Replication"), TEXT("Activation"), TEXT("Variable"), TEXT("ComponentTick"), TEXT("Sockets"), TEXT("Hidden"), TEXT("TransformCommon"), TEXT("Transform"), TEXT("LevelInstance"), TEXT("Input"), TEXT("Material Cache"), TEXT("DataLayers"), TEXT("WorldPartition") };
}

TArray<FPurrProbe::FNeed> FPurrProbe::Needed(const FProperty* Its, const UStruct* In, void* Container)
{
	TArray<FNeed> Out;
	TArray<FString> Parts;
	Its->GetMetaData(TEXT("EditCondition")).ParseIntoArray(Parts, TEXT("&&"));
	for (FString Part : Parts)
	{
		Part.TrimStartAndEndInline();
		FString Name = Part, Value = TEXT("True");
		if (Part.Split(TEXT("=="), &Name, &Value))
		{
			Value.Split(TEXT("::"), nullptr, &Value, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		}
		else if (Name.RemoveFromStart(TEXT("!")))
		{
			Value = TEXT("False");
		}
		if (FProperty* Is = In->FindPropertyByName(*Name.TrimStartAndEnd())) Out.Add({ Is, Is->ContainerPtrToValuePtr<void>(Container), Value.TrimStartAndEnd() });
	}
	return Out;
}

FPurrProbe::FPurrProbe(UWorld* InWorld, TArray<FString> InFields, TConstArrayView<const TCHAR*> InHarmless)
	: Fields(MoveTemp(InFields)), World(InWorld), Harmless(InHarmless)
{
}

TArray<FString> FPurrProbe::FCame::Lost() const
{
	return bEach ? Nothing.Difference(Something).Array() : Something.IsEmpty() ? Nothing.Array() : TArray<FString>();
}

FPurrProbe::FTold FPurrProbe::Ask() const
{
	for (TObjectIterator<UEdGraphNode> It; It; ++It) It->ClearCompilerMessage(); // As a build does, which says a thing of a node once
	const FListens Listens;
	const FPurrLevelText Text = FPurrBuild::LevelText(World, Fields);
	FTold Out = { Text.Purr + FString::Join(Text.Lines, TEXT("\n")) };
	for (const TPair<FString, TArray<uint8>>& One : Text.Files) Out.Purr += FString::Printf(TEXT("\n%s %s"), *One.Key, *FMD5::HashBytes(One.Value.GetData(), One.Value.Num()));
	Out.Said = Listens.Said;
	for (const FPurrSaid& One : Text.Errors) Out.Said += One.Text + TEXT("\n");
	return Out;
}

// Others that a setting may have
TArray<FString> FPurrProbe::Others(const FProperty* Its, const void* At) const
{
	TArray<FString> Out;
	const FString Is = Text(Its, At);
	const FNumericProperty* Number = CastField<FNumericProperty>(Its);
	if (CastField<FBoolProperty>(Its))
	{
		Out = { Is == TEXT("True") ? TEXT("False") : TEXT("True") };
	}
	else if (const UEnum* Enum = EnumOf(Its))
	{
		for (int32 i = 0; i < Enum->NumEnums() - 1; i++)
		{
			if (!Enum->HasMetaData(TEXT("Hidden"), i) && Enum->GetNameStringByIndex(i) != Is) Out.Add(Enum->GetNameStringByIndex(i));
		}
	}
	else if (Number)
	{
		const double Now = FCString::Atod(*Is);
		const double Least = Its->HasMetaData(TEXT("ClampMin")) ? FCString::Atod(*Its->GetMetaData(TEXT("ClampMin"))) : -MAX_dbl, Most = Its->HasMetaData(TEXT("ClampMax")) ? FCString::Atod(*Its->GetMetaData(TEXT("ClampMax"))) : MAX_dbl;
		for (const double One : { Now * 2 + 1, Now / 2, 0.0 })
		{
			const double May = FMath::Clamp(One, Least, Most);
			if (May != Now) Out.AddUnique(Number->IsInteger() ? FString::Printf(TEXT("%d"), int32(May)) : FString::SanitizeFloat(May));
		}
	}
	else if (const FStructProperty* Struct = CastField<FStructProperty>(Its))
	{
		const FName Name = Struct->Struct->GetFName();
		if (Name == NAME_Vector) Out = { TEXT("(X=2,Y=3,Z=4)") };
		if (Name == NAME_Rotator) Out = { TEXT("(Pitch=10,Yaw=20,Roll=30)") };
		if (Name == NAME_Vector2D) Out = { TEXT("(X=2,Y=3)") };
		if (Name == TEXT("MemberReference")) Out = { TEXT("(MemberName=\"Other\")") }; // A function
		if (Name == NAME_Transform) Out = { TEXT("(Rotation=(X=0,Y=0,Z=0.7071068,W=0.7071068),Translation=(X=2,Y=3,Z=4),Scale3D=(X=2,Y=2,Z=2))") };
	}
	else if (CastField<FNameProperty>(Its))
	{
		Out = { TEXT("Other") };
	}
	else if (const FClassProperty* Class = CastField<FClassProperty>(Its))
	{
		if (Class->MetaClass && Class->MetaClass->IsChildOf(UNavAreaBase::StaticClass())) Out = { UNavArea_Obstacle::StaticClass()->GetPathName() };
	}
	else if (const FObjectProperty* Object = CastField<FObjectProperty>(Its))
	{
		for (const TPair<const UClass*, UObject*>& One : Another)
		{
			const FString Other = One.Value ? One.Value->GetPathName() : FString(TEXT("None"));
			if ((Object->PropertyClass->IsChildOf(One.Key) || (One.Value && One.Value->IsA(Object->PropertyClass))) && Is != Other) Out = { Other };
		}
	}
	return Out;
}

bool FPurrProbe::IsHarmless(const FString& Key) const
{
	return Algo::AnyOf(Harmless, [&Key](const TCHAR* One) { return Key.MatchesWildcard(One, ESearchCase::CaseSensitive); });
}

void FPurrProbe::One(FProperty* Member, FProperty* Leaf, void* At, const FString& Path, const TArray<FNeed>& Ons)
{
	// A node's pin has the setting's value, and one with a wire has none of its own
	const UAnimGraphNode_Base* const Node = Cast<UAnimGraphNode_Base>(Of);
	const auto PinOf = [&]() -> UEdGraphPin* { UEdGraphPin* Is = Node ? Node->FindPin(Leaf->GetFName(), EGPD_Input) : nullptr; return Is && !Is->bHidden ? Is : nullptr; };
	if (PinOf() && PinOf()->LinkedTo.Num())
	{
		return;
	}
	const TArray<FString> Values = Others(Leaf, At);
	const FString Key = Member->GetOwnerClass()->GetName() + TEXT(".") + Path;
	FCame& Its = Came.FindOrAdd(Key);
	Its.bEach = EnumOf(Leaf) != nullptr;
	if (Values.IsEmpty())
	{
		Its.Nothing.Add(TEXT("untried ") + Leaf->GetCPPType());
		return;
	}
	const auto Put = [&](const FString& Value)
	{
		const FObjectProperty* const Object = CastField<FObjectProperty>(Leaf);
		Object && !CastField<FClassProperty>(Leaf) ? Object->SetObjectPropertyValue(At, StaticFindObject(Object->PropertyClass, nullptr, *Value)) : (void)Leaf->ImportText_Direct(*Value, At, Of, PPF_None);
		if (UEdGraphPin* Pin = PinOf()) Pin->DefaultValue = Value;
	};
	const FWires Wires(Of, Member);
	const FRest Rest(Of, Member);
	TArray<FString> Was;
	for (const FNeed& On : Ons) Was.Add(Text(On.Is, On.At));
	const FString Had = Text(Leaf, At);
	FTold First = Base;
	if (Ons.Num())
	{
		Change(Of, Member, Leaf, [&] { for (const FNeed& On : Ons) On.Is->ImportText_Direct(*On.Value, On.At, Of, PPF_None); });
		First = Ask();
	}
	FString Shown;
	for (const FString& Value : Values)
	{
		Change(Of, Member, Leaf, [&] { Rest.Back(); Put(Value); });
		const FTold Now = Ask();
		const bool bSaid = Now.Said != First.Said || (Ons.Num() && First.Said != Base.Said); // (...or its tick box alone is said)
		(Now.Purr != First.Purr || bSaid ? Its.Something : Its.Nothing).Add(Value);
		Its.bSaid |= bSaid;
		Shown = bSaid && Shown.IsEmpty() ? (Now.Said != First.Said ? Now.Said : First.Said).Replace(TEXT("\n"), TEXT(" | ")) : Shown;
	}
	Change(Of, Member, Leaf, [&]
	{
		Rest.Back();
		Leaf->ImportText_Direct(*Had, At, Of, PPF_None);
		for (int32 i = 0; i < Ons.Num(); i++) Ons[i].Is->ImportText_Direct(*Was[i], Ons[i].At, Of, PPF_None);
	});
	Wires.Back();
	Count++;
	if (Shown.Len())
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      SAID %s %s: %s"), *Setup, *Key, *Shown);
	}
	const FTold After = Ask();
	if (After.Purr != Base.Purr || After.Said != Base.Said)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      KEPT %s %s: %s -> %s"), *Setup, *Key, *Base.Said.Replace(TEXT("\n"), TEXT(" | ")), *After.Said.Replace(TEXT("\n"), TEXT(" | ")));
		Base = After;
	}
}

void FPurrProbe::In(FProperty* Member, const UStruct* Is, void* Container, const FString& Path, const FString& Above, const TArray<FNeed>& Needs)
{
	// Details have only the name of an event that a state or a transition sends
	const bool bSends = Is->GetFName() == TEXT("AnimNotifyEvent") && Of->IsA<UAnimStateNodeBase>();
	for (TFieldIterator<FProperty> It(Is); It; ++It)
	{
		FProperty* Its = *It;
		const FString Category = Its->HasMetaData(TEXT("Category")) ? Its->GetMetaData(TEXT("Category")) : Above;
		const bool bNotifies = Its->GetFName() == TEXT("Notifies"); // Which have Details of their own
		if ((bSends && Its->GetFName() != TEXT("NotifyName")) || (!Member && From && !Its->GetOwnerClass()->IsChildOf(From)) || (!Member && But && Its->GetOwnerClass()->IsChildOf(But)))
		{
			continue;
		}
		if ((!Its->HasAnyPropertyFlags(CPF_Edit) && !bNotifies) || Its->HasAnyPropertyFlags(CPF_EditConst | CPF_Transient | CPF_Deprecated) || (Its->HasAnyPropertyFlags(CPF_DisableEditOnInstance) && !Of->IsTemplate() && !Of->IsAsset()) || Its->HasMetaData(TEXT("InlineEditConditionToggle"))
			|| FEditorCategoryUtils::IsCategoryHiddenFromClass(Of->GetClass(), Category) || Algo::AnyOf(Looks, [&Category](const TCHAR* One) { return Category.StartsWith(One); }))
		{
			continue;
		}
		const FString Called = (Path.IsEmpty() ? FString() : Path + TEXT(".")) + Its->GetName();
		void* At = Its->ContainerPtrToValuePtr<void>(Container);
		FProperty* Whose = Member ? Member : Its;
		TArray<FNeed> Ons = Needs;
		Ons.Append(Needed(Its, Is, Container));
		if (const FStructProperty* Struct = CastField<FStructProperty>(Its); Struct && !IsWhole(Struct->Struct))
		{
			const int32 Had = Came.Num(), Tried = Count;
			In(Whose, Struct->Struct, At, Called, Category, Ons);
			if (Came.Num() == Had && Count == Tried) // Details have a way of their own to set it
			{
				Came.FindOrAdd(Whose->GetOwnerClass()->GetName() + TEXT(".") + Called).Nothing.Add(TEXT("untried ") + Struct->Struct->GetName());
			}
		}
		else if (const FArrayProperty* Array = CastField<FArrayProperty>(Its))
		{
			const FStructProperty* Inner = CastField<FStructProperty>(Array->Inner);
			FScriptArrayHelper All(Array, At);
			if (Inner && All.Num() && Inner->Struct->GetFName() != TEXT("OptionalPinFromProperty")) // (Which of a node's settings have pins)
			{
				In(Whose, Inner->Struct, All.GetRawPtr(0), Called, Category, Ons);
			}
		}
		else
		{
			One(Whose, Its, At, Called, Ons);
		}
	}
}

void FPurrProbe::Each(UObject* Object)
{
	Of = Object;
	Count = 0;
	Base = Ask();
	Check(Base.Said.IsEmpty(), *FString::Printf(TEXT("nothing is said of %s as it's made: %s"), *Setup, *Base.Said.Replace(TEXT("\n"), TEXT(" | "))));
	const double Began = FPlatformTime::Seconds();
	In(nullptr, Of->GetClass(), Of, FString(), FString(), {});
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d settings of %s's %s in %.1f s"), Count, *Setup, *Of->GetClass()->GetName(), FPlatformTime::Seconds() - Began);
}

void FPurrProbe::Judge(TConstArrayView<FString> Warned, int32 Least) const
{
	bool bLost = false;
	for (const TPair<FString, FCame>& One : Came)
	{
		for (const FString& Value : One.Value.Lost())
		{
			if (!IsHarmless(One.Key) && !IsHarmless(One.Key + TEXT("=") + Value))
			{
				bLost = true;
				Check(false, *FString::Printf(TEXT("%s=%s does nothing in the match, and nothing says so. Use it, or warn of it"), *One.Key, *Value));
			}
		}
		if (One.Value.Nothing.IsEmpty() && Algo::AnyOf(Harmless, [&One](const TCHAR* Its) { return One.Key == Its; }))
		{
			Check(false, *FString::Printf(TEXT("%s does something by now. Take it out of Harmless"), *One.Key));
		}
	}
	for (const FString& One : Warned)
	{
		const FCame* Is = Came.Find(One);
		if (Is && !Is->bSaid) Check(false, *FString::Printf(TEXT("%s is warned of"), *One)); // (A setting that this Unreal hasn't got isn't there)
	}
	Check(!bLost && Came.Num() >= Least, *FString::Printf(TEXT("each of %d settings counts in the match, is warned of or is listed as harmless"), Came.Num()));
}
