#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

/** Works out what shows, as drawing a window does, which an editor with no screen never does: a list makes its rows then. */
inline void LayOut(const TSharedRef<SWidget>& Of, bool bTop = true)
{
	if (bTop)
	{
		Of->SlatePrepass(1.0f);
	}
	const FString Kind = Of->GetTypeAsString();
	if (Kind.StartsWith(TEXT("SListView")) || Kind.Contains(TEXT("TreeView")) || Kind == TEXT("SDetailTree") || Kind == TEXT("SDetailsView") || Kind == TEXT("SSceneOutliner"))
	{
		Of->Tick(FGeometry::MakeRoot(FVector2f(4000, 200000), FSlateLayoutTransform()), FPlatformTime::Seconds(), 0.1f);
	}
	FChildren* Its = Of->GetAllChildren();
	for (int32 i = 0; i < Its->Num(); i++)
	{
		LayOut(Its->GetChildAt(i), false);
	}
}

/** What a window's widgets say, each text with a | after it. What isn't shown says nothing. */
inline FString TextIn(const TSharedRef<SWidget>& Of)
{
	FString Out = Of->GetType() == "STextBlock" ? StaticCastSharedRef<STextBlock>(Of)->GetText().ToString() + TEXT("|") : FString();
	// A toolbar's row has in GetAllChildren only what it last arranged to draw
	FChildren* Its = Of->GetType() == "SClippingHorizontalBox" ? Of->GetChildren() : Of->GetAllChildren();
	for (int32 i = 0; i < Its->Num(); i++)
	{
		Out += Its->GetChildAt(i)->GetVisibility() == EVisibility::Collapsed ? FString() : TextIn(Its->GetChildAt(i));
	}
	return Out;
}

/** Presses the button with that text and no other. False where there's none to press. */
inline bool Press(const TSharedRef<SWidget>& In, const FString& Name)
{
	if (In->GetType() == "SButton")
	{
		const bool bIs = TextIn(In) == Name + TEXT("|") && In->GetVisibility() != EVisibility::Collapsed && In->IsEnabled();
		if (bIs)
		{
			StaticCastSharedRef<SButton>(In)->SimulateClick();
		}
		return bIs;
	}
	FChildren* Its = In->GetAllChildren();
	for (int32 i = 0; i < Its->Num(); i++)
	{
		if (Its->GetChildAt(i)->GetVisibility() != EVisibility::Collapsed && Press(Its->GetChildAt(i), Name))
		{
			return true;
		}
	}
	return false;
}
