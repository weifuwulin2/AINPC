#include "UI/PlayerDialogueWidget.h"
#include "AINPCPlayerController.h"
#include "Input/Events.h"

void UPlayerDialogueWidget::SubmitMessage(const FString& Message)
{
	if (!Message.IsEmpty())
	{
		OnMessageSubmitted.Broadcast(Message);
	}
}

FReply UPlayerDialogueWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (AAINPCPlayerController* PC = GetOwningPlayer<AAINPCPlayerController>())
		{
			PC->ToggleChat();
		}
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}