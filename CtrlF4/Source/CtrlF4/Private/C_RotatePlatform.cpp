// Fill out your copyright notice in the Description page of Project Settings.


#include "C_RotatePlatform.h"

// Sets default values for this component's properties
UC_RotatePlatform::UC_RotatePlatform()
{
	PrimaryComponentTick.bCanEverTick = true;
}


// Called every frame
void UC_RotatePlatform::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	//***블루프린트 Make Rotator는 X(Roll), Y(Pitch), Z(Yaw) 순서
	//C++ FRotator 생성자는(Pitch, Yaw, Roll) 순서!
	const FRotator DeltaRotation = FRotator(YRotate, ZRotate, XRotate) * DeltaTime;

	if (AActor* Owner = GetOwner()) {
		Owner->AddActorLocalRotation(DeltaRotation);
	}
}

