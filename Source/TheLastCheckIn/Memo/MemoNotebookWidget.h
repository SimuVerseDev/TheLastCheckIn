#pragma once

#include "CoreMinimal.h"
#include "Memo/MemoBoardWidget.h"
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
protected:
    UPROPERTY(EditDefaultsOnly, Category="Memo|Notebook")
    TObjectPtr<UFont> KoreanFont;
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
private:
    UFUNCTION()
    void ExitReader();
    TWeakObjectPtr<AMemoNotebookActor> NotebookReference;
};
