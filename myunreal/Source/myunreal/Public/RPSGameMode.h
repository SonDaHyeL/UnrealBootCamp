// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RPSGameMode.generated.h"

/**
 * 
 */
UCLASS()
class MYUNREAL_API ARPSGameMode : public AGameModeBase
{
	GENERATED_BODY()

	//블루프린트에서 호출 가능하게 하는 것.
	UFUNCTION(BlueprintCallable, Category = "한글최고")
	int RPSResultCalculate(int player, int enemy);

	UFUNCTION(BlueprintCallable, Category = "한글최고")
	void TestPrint();
};
