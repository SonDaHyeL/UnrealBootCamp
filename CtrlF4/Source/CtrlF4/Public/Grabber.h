
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"

#include "PhysicsEngine/PhysicsHandleComponent.h"

#include "Grabber.generated.h"


UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class CTRLF4_API UGrabber : public USceneComponent
{
	GENERATED_BODY()

private:
	UPROPERTY(EditAnywhere)
	float MaxGrabDistance = 400; //최대

	UPROPERTY(EditAnywhere)
	float GrabRadius = 100; //잡는손크기

	UPROPERTY(EditAnywhere)
	float HoldDistance = 200; //들고있는거리



	UPhysicsHandleComponent* GetPhysicsHandle() const;
	bool GetFrabableInReach(FHitResult& OutHitResult) const;

public:

	UFUNCTION(BlueprintCallable)
	void Grab();

	UFUNCTION(BlueprintCallable)
	void Release();



public:
	// Sets default values for this component's properties
	UGrabber();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};