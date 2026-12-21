#include "Grabber.h"

UPhysicsHandleComponent* UGrabber::GetPhysicsHandle() const
{
	UPhysicsHandleComponent* Result = GetOwner()->FindComponentByClass<UPhysicsHandleComponent>();
	if (Result == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("Grabber requires a UPhysicsHandleComponent"));
	}
	return Result;
}

bool UGrabber::GetFrabableInReach(FHitResult& OutHitResult) const
{
	UPhysicsHandleComponent* PhysicsHandle = GetPhysicsHandle();
	if (PhysicsHandle)
	{
		FVector Start = GetComponentLocation(); //시작점 
		FVector End = Start + GetForwardVector() * MaxGrabDistance; // 끝점

		//화면에 디버그용 그림 그리는 함수 c++은 기본으로 안나옴
		DrawDebugLine(GetWorld(), Start, End, FColor::Red, false, 5);
		DrawDebugSphere(GetWorld(), End, 10, 10, FColor::Blue, false, 5);


		FCollisionShape Sphere = FCollisionShape::MakeSphere(GrabRadius);

		return GetWorld()->SweepSingleByChannel(
			OutHitResult,
			Start, End,
			FQuat::Identity,
			ECC_GameTraceChannel2,
			Sphere);
	}
	return false;
}

void UGrabber::Grab()
{
	UPhysicsHandleComponent* Physicshandle = GetPhysicsHandle();
	if (Physicshandle == nullptr)
		return;

	FHitResult HitResult;
	if (GetFrabableInReach(HitResult))
	{
		//맞은애의 정보
		UPrimitiveComponent* HitComponment = HitResult.GetComponent();
		HitComponment->SetSimulatePhysics(true); //물리연산을 켜줘야 따라옴.
		HitComponment->WakeAllRigidBodies();//물체가 가만히 있을때는 엔진이 최적화 한다고

		AActor* HitActor = HitResult.GetActor();
		HitActor->Tags.Add("Grabbed"); //글랩한건지 아닌건지 체크하는 태그

		//기존에 부착했던 엑터 밖으로 뺀다., 월드 포지션 유지(현재모양 그대로)
		HitActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Physicshandle->GrabComponentAtLocationWithRotation(
			HitComponment,
			NAME_None,
			HitResult.ImpactPoint,
			GetComponentRotation()); //내 그랩 씬컴포넌트의 회전값 유지.
	}
}

void UGrabber::Release()
{
	UPhysicsHandleComponent* PhysicsHandle = GetPhysicsHandle();
	if (PhysicsHandle && PhysicsHandle->GetGrabbedComponent())
	{
		//잡았던 물체
		AActor* GrabbedActor = PhysicsHandle->GetGrabbedComponent()->GetOwner();
		GrabbedActor->Tags.Remove("Grabbed");
		PhysicsHandle->ReleaseComponent();
	}
}

// Sets default values for this component's properties
UGrabber::UGrabber()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


// Called when the game starts
void UGrabber::BeginPlay()
{
	Super::BeginPlay();

	// ...

}


// Called every frame
void UGrabber::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UPhysicsHandleComponent* PhysicsHandle = GetPhysicsHandle();
	if (PhysicsHandle && PhysicsHandle->GetGrabbedComponent())
	{
		FVector TargetLocation = GetOwner()->GetActorLocation() + GetForwardVector() * HoldDistance;
		FRotator Rotator = GetComponentRotation();
		PhysicsHandle->SetTargetLocationAndRotation(TargetLocation, Rotator);
	}



}