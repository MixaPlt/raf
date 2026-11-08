#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafSaveTypes.h"
#include "RafWorldEntryWidget.generated.h"

class UButton;
class UTextBlock;

/** Called with the ID of the world the player picked */
DECLARE_DELEGATE_OneParam(FRafWorldPickedDelegate, const FString&);

/**
 *  One saved world in the main menu's load panel: a button with the world's name, then its map, time played and
 *  when it was last played. Clicking it picks the world, which the menu then hosts.
 *
 *  It works as it is: with no Blueprint, it builds a plain button, which the menu styles like its Host button. For a
 *  look of its own, make a Widget Blueprint from it with a Button named EntryButton and TextBlocks named NameText and
 *  DetailsText, and set it as World Entry Class on the main menu widget.
 */
UCLASS()
class URafWorldEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Called when the player picks this world */
	FRafWorldPickedDelegate OnPicked;

	/** Shows World */
	void SetWorld(const FRafWorldInfo& World);

	/** Gives an entry built without a Blueprint the look of Source, a button with a TextBlock in it such as the menu's Host button */
	void CopyLook(const UButton& Source);

protected:

	/** Builds a plain button when no Blueprint gives the entry its widgets, and listens for clicks */
	virtual void NativeOnInitialized() override;

	/** Called after the entry shows a world. Implement it for Blueprint styling. */
	UFUNCTION(BlueprintImplementableEvent, Category="Menu")
	void OnWorldSet(const FRafWorldInfo& World);

	/** The button that picks the world */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UButton> EntryButton;

	/** The world's name */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	/** The world's map, time played and when it was last played */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailsText;

private:

	/** Passes the click on to OnPicked */
	UFUNCTION()
	void HandleClicked();

	/** ID of the world shown */
	FString WorldId;

	/** True when NativeOnInitialized built the widgets, which CopyLook may then restyle */
	bool bBuiltInCode = false;
};
