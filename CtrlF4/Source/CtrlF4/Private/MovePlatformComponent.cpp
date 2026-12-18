// Fill out your copyright notice in the Description page of Project Settings.


#include "MovePlatformComponent.h"

// Sets default values for this component's properties
UMovePlatformComponent::UMovePlatformComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}



// Called every frame
void UMovePlatformComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	
	ElapsedTime += DeltaTime;

	if (ElapsedTime >= MoveTime) {
		ElapsedTime -= MoveTime;
		Direction *= -1.0f;
	}
	
	const FVector MoveDir = FVector(XMove, YMove, ZMove).GetSafeNormal(0.0001f);

	const FVector DeltaLocation = Direction * MoveSpeed * DeltaTime * MoveDir;

	if (AActor* Owner = GetOwner()) {
		Owner->AddActorWorldOffset(DeltaLocation, false, nullptr, ETeleportType::None);
	}

}

