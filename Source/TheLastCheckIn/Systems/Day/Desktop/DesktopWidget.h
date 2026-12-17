#pragma once

#include "CoreMinimal.h"
#include "Systems/Day/Desktop/DesktopSurfaceWidget.h"
#include "DesktopWidget.generated.h"

/** Base for WBP_Desktop. Owns input only while the desktop is on screen. */
UCLASS()
class THELASTCHECKIN_API UDesktopWidget : public UDesktopSurfaceWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Desktop")
	void CloseDesktop();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void ReleaseDesktopInput();
	TWeakObjectPtr<APlayerController> InputOwner;
	bool bInputCaptured = false;
	bool bPreviousCursor = false;
	bool bPreviousDebugMessages = false;
};
