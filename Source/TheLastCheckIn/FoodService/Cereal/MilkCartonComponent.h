#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MilkCartonComponent.generated.h"

/*
이 컴포넌트가 붙은 물건은 우유팩으로 취급한다.
들고 우유 스테이션을 바라보고 E를 누르면 우유 스테이션이 채워진다.
*/
UCLASS(ClassGroup = (Food), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UMilkCartonComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMilkCartonComponent();

	// Interactor가 손에 든 우유팩 (없으면 nullptr)
	static UMilkCartonComponent* FindHeldBy(const AActor* Interactor);

	int32 GetServingsPerCarton() const
	{
		return ServingsPerCarton;
	}

protected:
	// 우유팩 하나로 채워지는 인분
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal", meta = (ClampMin = "1"))
	int32 ServingsPerCarton = 8;
};
