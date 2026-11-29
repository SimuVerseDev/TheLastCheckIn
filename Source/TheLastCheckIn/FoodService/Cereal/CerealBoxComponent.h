#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CerealBoxComponent.generated.h"

class UStaticMesh;

/*
이 컴포넌트가 붙은 물건은 시리얼 박스로 취급한다.
들고 시리얼 디스펜서를 바라보고 E를 누르면 디스펜서가 채워진다.
*/
UCLASS(ClassGroup = (Food), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UCerealBoxComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCerealBoxComponent();

	// Interactor가 손에 든 시리얼 박스 (없으면 nullptr)
	static UCerealBoxComponent* FindHeldBy(const AActor* Interactor);

	UStaticMesh* GetFillMesh() const
	{
		return FillMesh;
	}

protected:
	// 디스펜서 통 안에 보일 시리얼 메시. 비워 두면 디스펜서에 지정된 메시를 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	TObjectPtr<UStaticMesh> FillMesh;
};
