#pragma once

#include "CoreMinimal.h"
#include "Systems/Day/Memo/MemoBoardWidget.h"
#include "MemoNotebookWidget.generated.h"

class AMemoNotebookActor;
class UFont;

/** Native notebook layout reusing the memo reader's text, scrolling and display logic. */
UCLASS()
class THELASTCHECKIN_API UMemoNotebookWidget : public UMemoBoardWidget
{
    GENERATED_BODY()
public:
    UMemoNotebookWidget(const FObjectInitializer& ObjectInitializer);
    void InitializeNotebook(AMemoNotebookActor* Notebook);
    bool DisplaySpread(
    const FText& Title,
    const FText& LeftBody,
    const FText& RightBody,
    int32 LeftPageNumber,
    bool bHasRightPage);
protected:
    UPROPERTY(EditDefaultsOnly, Category="Memo|Notebook")
    TObjectPtr<UFont> KoreanFont;
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    UPROPERTY(EditDefaultsOnly, Category="Memo|Notebook")
    TObjectPtr<UFont> InterfaceFont;
private:
    UFUNCTION()
    void ExitReader();
    TWeakObjectPtr<AMemoNotebookActor> NotebookReference;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RightBodyText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> LeftPageText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RightPageText;

    UPROPERTY(Transient)
    TObjectPtr<UScrollBox> RightScroll;
};
