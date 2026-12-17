#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/UI/UILayers.h"
#include "CinematicSkipWidget.generated.h"

class UProgressBar;
class UTextBlock;

// 시네마틱 중 우측 하단에 "길게 눌러 건너뛰기" 안내와 진행 게이지를 보여줍니다.
UCLASS()
class THELASTCHECKIN_API UCinematicSkipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 전화 자막보다 위에 그립니다.
	static constexpr int32 ViewportZOrder = UILayer::PhoneSubtitle + 1;

	void SetPromptText(const FText& Text);
	// 0~1
	void SetProgress(float Progress);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY()
	TObjectPtr<UTextBlock> Label;

	UPROPERTY()
	TObjectPtr<UProgressBar> Gauge;
};
