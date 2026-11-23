#include "UI/ItemIcon.h"
#include "Items/ItemDefinition.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

UWidget* ItemIconUI::WithIcon(UWidgetTree& Tree, const UItemDefinition* Item, UWidget* Content, float IconSize)
{
	UTexture2D* Texture = Item ? Item->Icon.LoadSynchronous() : nullptr;
	if (!Texture)
	{
		return Content;
	}

	UImage* Icon = Tree.ConstructWidget<UImage>();
	Icon->SetBrushFromTexture(Texture);
	Icon->SetDesiredSizeOverride(FVector2D(IconSize));

	UHorizontalBox* Row = Tree.ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(Icon);
	IconSlot->SetVerticalAlignment(VAlign_Center);
	IconSlot->SetPadding(FMargin(12, 8, 0, 8));
	if (Content)
	{
		UHorizontalBoxSlot* ContentSlot = Row->AddChildToHorizontalBox(Content);
		ContentSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ContentSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Row;
}
