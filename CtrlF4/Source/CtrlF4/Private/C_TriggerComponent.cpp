// Fill out your copyright notice in the Description page of Project Settings.


#include "C_TriggerComponent.h"

UC_TriggerComponent::UC_TriggerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UC_TriggerComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UC_TriggerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	IsOpen = false;
	AActor* Actor = GetAcceptbleActor();
	if (Actor != nullptr) {
		UPrimitiveComponent* Component = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
		{
			if (Component != nullptr) Component->SetSimulatePhysics(false); //물리연산 끔
			IsOpen = true;
		}

		Actor->AttachToComponent(this, FAttachmentTransformRules::KeepWorldTransform);
	}
}

//충돌 체크 해서 감지한거 리턴
AActor* UC_TriggerComponent::GetAcceptbleActor() const
{
	TArray<AActor*> Actors;
	GetOverlappingActors(Actors);

	//AActor 베열 안의 액터들 하나씩 가져옴
	for (AActor* Actor : Actors) {
		bool HasAcceptableTag = Actor->ActorHasTag(AcceptableActorTag); //우리가 움직일 태그가 맞는지 체크
		bool IsGrabbed = Actor->ActorHasTag("Grabbed");

		if (HasAcceptableTag && !IsGrabbed) {

			return Actor;
		}
	}
	return nullptr;
}
