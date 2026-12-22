// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "C_TriggerComponent.generated.h"

/**
 * 
 */
//classgroup : 컴포넌트 추가 시 목록에 커스펌 표시
//BlueprintSpawnableComponent: 블루프린트에 Add 버튼 눌렀을 떄 노출되게 함.
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class CTRLF4_API UC_TriggerComponent : public UBoxComponent
{
	GENERATED_BODY()
public:
	UC_TriggerComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, 
		ELevelTick TickType, 
		FActorComponentTickFunction* ThisTickFunction) override;

	AActor* GetAcceptbleActor() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool IsOpen;

private:
	UPROPERTY(EditAnywhere)
	FName AcceptableActorTag;


};
