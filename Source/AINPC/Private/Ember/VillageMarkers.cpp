#include "Ember/VillageLife.h"
#include "CoreMinimal.h"

namespace Village
{
	void BuildMarker(bool bHearth, bool bMine, TFunctionRef<void(const TCHAR*, FVector, FVector, FRotator)> Piece)
	{
		auto Add = [&Piece](const TCHAR* Mesh, const FVector& Size, const FVector& Loc, const FRotator& Rot)
		{
			Piece(Mesh, Loc, Size, Rot);
		};

		if (bHearth)
		{
			// Stone fire pit ring with raised bonfire cone
			const FRotator Flat(0.f, 0.f, 0.f);
			Add(TEXT("Cylinder"), FVector(220.f, 220.f, 30.f), FVector(0.f, 0.f, 15.f), Flat);
			Add(TEXT("Cylinder"), FVector(150.f, 150.f, 40.f), FVector(0.f, 0.f, 50.f), Flat);
			Add(TEXT("Cone"), FVector(90.f, 90.f, 160.f), FVector(0.f, 0.f, 130.f), Flat);
			Add(TEXT("Cone"), FVector(55.f, 55.f, 110.f), FVector(40.f, 10.f, 210.f), FRotator(12.f, 30.f, 0.f));
			Add(TEXT("Cone"), FVector(50.f, 50.f, 90.f), FVector(-35.f, 20.f, 195.f), FRotator(-10.f, -25.f, 0.f));
			// Standing stones around the pit
			Add(TEXT("Cube"), FVector(45.f, 30.f, 90.f), FVector(145.f, 0.f, 45.f), FRotator(0.f, 0.f, 4.f));
			Add(TEXT("Cube"), FVector(45.f, 30.f, 80.f), FVector(-140.f, 30.f, 40.f), FRotator(0.f, 20.f, -3.f));
			Add(TEXT("Cube"), FVector(30.f, 45.f, 85.f), FVector(10.f, 150.f, 42.f), FRotator(0.f, 80.f, 0.f));
			Add(TEXT("Cube"), FVector(30.f, 40.f, 70.f), FVector(-20.f, -150.f, 35.f), FRotator(0.f, 70.f, 2.f));
			Add(TEXT("Sphere"), FVector(40.f, 40.f, 30.f), FVector(0.f, 0.f, 20.f), Flat);
		}
		else if (bMine)
		{
			// Rock outcrop with crystal shards
			Add(TEXT("Cylinder"), FVector(260.f, 260.f, 60.f), FVector(0.f, 0.f, 30.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(220.f, 160.f, 120.f), FVector(0.f, 0.f, 110.f), FRotator(0.f, 10.f, 0.f));
			Add(TEXT("Cube"), FVector(150.f, 140.f, 90.f), FVector(120.f, -40.f, 105.f), FRotator(0.f, 25.f, 8.f));
			Add(TEXT("Cube"), FVector(140.f, 120.f, 100.f), FVector(-110.f, 50.f, 100.f), FRotator(0.f, -18.f, -6.f));
			// Crystal shards
			Add(TEXT("Cone"), FVector(40.f, 40.f, 150.f), FVector(20.f, -10.f, 240.f), FRotator(8.f, 20.f, 0.f));
			Add(TEXT("Cone"), FVector(32.f, 32.f, 110.f), FVector(70.f, 40.f, 220.f), FRotator(-10.f, 60.f, 0.f));
			Add(TEXT("Cone"), FVector(28.f, 28.f, 90.f), FVector(-50.f, 20.f, 210.f), FRotator(12.f, -30.f, 0.f));
			Add(TEXT("Cone"), FVector(24.f, 24.f, 70.f), FVector(-20.f, -60.f, 200.f), FRotator(5.f, 100.f, 0.f));
			// Timber frame at the entrance
			Add(TEXT("Cube"), FVector(16.f, 16.f, 130.f), FVector(80.f, -100.f, 65.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(16.f, 16.f, 130.f), FVector(-80.f, -100.f, 65.f), FRotator::ZeroRotator);
		}
		else
		{
			// Trading post: awning over stacked ingots
			Add(TEXT("Cube"), FVector(260.f, 180.f, 20.f), FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(14.f, 14.f, 140.f), FVector(-115.f, -75.f, 70.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(14.f, 14.f, 140.f), FVector(115.f, -75.f, 70.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(14.f, 14.f, 140.f), FVector(-115.f, 75.f, 70.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(14.f, 14.f, 140.f), FVector(115.f, 75.f, 70.f), FRotator::ZeroRotator);
			Add(TEXT("Cube"), FVector(280.f, 200.f, 14.f), FVector(0.f, 0.f, 148.f), FRotator(0.f, 0.f, 3.f));
			// Ingot stacks on the counter
			Add(TEXT("Cube"), FVector(60.f, 28.f, 18.f), FVector(-60.f, 0.f, 32.f), FRotator(0.f, 8.f, 0.f));
			Add(TEXT("Cube"), FVector(60.f, 28.f, 18.f), FVector(-55.f, 5.f, 50.f), FRotator(0.f, -6.f, 0.f));
			Add(TEXT("Cube"), FVector(60.f, 28.f, 18.f), FVector(-58.f, 2.f, 68.f), FRotator(0.f, 4.f, 0.f));
			Add(TEXT("Cube"), FVector(60.f, 28.f, 18.f), FVector(45.f, -10.f, 32.f), FRotator(0.f, -12.f, 0.f));
			Add(TEXT("Cube"), FVector(60.f, 28.f, 18.f), FVector(48.f, -5.f, 50.f), FRotator(0.f, 6.f, 0.f));
			// Sign board
			Add(TEXT("Cube"), FVector(10.f, 120.f, 50.f), FVector(-130.f, 0.f, 120.f), FRotator(0.f, 0.f, 0.f));
		}
	}
}
