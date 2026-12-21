// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "C_MovingPlatform.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class CTRLF4_API UC_MovingPlatform : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UC_MovingPlatform();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	//변수 선언들. 
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move")
	float XMove = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move")
	float YMove = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move")
	float ZMove = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move")
	float MoveSpeed = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move")
	float MoveTime = 2.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Move")
	float Direction = 1.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Move")
	float ElapsedTime = 0.0f;
		
};