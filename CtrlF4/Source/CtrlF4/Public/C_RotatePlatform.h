// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "C_RotatePlatform.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class CTRLF4_API UC_RotatePlatform : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UC_RotatePlatform();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	// Called when the game starts
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotate")
	float XRotate = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotate")
	float YRotate = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotate")
	float ZRotate = 0.0f;
			
};
