// Fill out your copyright notice in the Description page of Project Settings.


#include "RPSGameMode.h"

int ARPSGameMode::RPSResultCalculate(int player, int enemy)
{

	const int S = 0;
	const int R = 1;
	const int P = 2;
	int result = 0;

	if (player == enemy) result = 0; //비김
	else if (player == S && enemy == P || player == R && enemy == S || player == P && enemy == R) result = 1; //이김
	else result = 2;
	return result;
}

void ARPSGameMode::TestPrint()
{
	UE_LOG(LogTemp, Log, TEXT("이건 기본 로그 메시지다."));
	UE_LOG(LogTemp, Warning, TEXT("이건 경고 메시지다."));
	UE_LOG(LogTemp, Error, TEXT("이건 에러 메시지다."));
}
