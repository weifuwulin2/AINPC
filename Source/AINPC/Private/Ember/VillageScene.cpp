#include "Ember/EmberwatchSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Pawn.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

// Meshes are instanced by material and shape, including the distant mountains.
namespace
{
class FHamlet
{
	AActor* Site;
	FTransform Frame;
	TMap<int32, UInstancedStaticMeshComponent*> Groups;
	int32 PlotGroup = 0;
	void Piece(int32 Shape, FVector Center, FVector Size, int32 Color, FRotator Rotation)
	{
		static const FLinearColor Palette[] = {
			{.074f,.031f,.016f}, {.48f,.225f,.068f}, {.86f,.67f,.42f}, {.32f,.044f,.021f},
			{.63f,.14f,.04f}, {.215f,.238f,.25f}, {.035f,.04f,.055f}, {4.f,1.68f,.3f},
			{.025f,.123f,.083f}, {.19f,.29f,.115f}, {.022f,.29f,.32f}, {.39f,.25f,.123f},
			{.145f,.221f,.28f}, {.39f,.44f,.432f}, {.66f,.429f,.09f}, {.84f,.84f,.78f}
		};
		static const TCHAR* Meshes[] = {TEXT("Cube"),TEXT("Cylinder"),TEXT("Cone"),TEXT("Sphere")};
		auto*& Group = Groups.FindOrAdd(PlotGroup * 64 + Shape * 16 + Color);
		if (!Group)
		{
			auto* Asset = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"),Meshes[Shape],Meshes[Shape]));
			if (!Asset) return;
			Group = NewObject<UInstancedStaticMeshComponent>(Site);
			Group->SetupAttachment(Site->GetRootComponent());
			Group->SetStaticMesh(Asset);
			Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Group->SetCanEverAffectNavigation(false);
			Group->SetCastShadow(Color != 7 && Color != 12);
			Group->RegisterComponent();
			auto* Source = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (auto* Mat = Group->CreateDynamicMaterialInstance(0,Source))
				Mat->SetVectorParameterValue(TEXT("Color"), Palette[Color]);
		}
		Group->AddInstance(FTransform(Rotation, Center, Size / 100.) * Frame);
	}
	void B(FVector C, FVector D, int I, FRotator R = FRotator::ZeroRotator) { Piece(0,C,D,I,R); }
	void Y(FVector C, FVector D, int I, FRotator R = FRotator::ZeroRotator) { Piece(1,C,D,I,R); }
	void K(FVector C, FVector D, int I, FRotator R = FRotator::ZeroRotator) { Piece(2,C,D,I,R); }
	void S(FVector C, FVector D, int I, FRotator R = FRotator::ZeroRotator) { Piece(3,C,D,I,R); }
	void Solid(FVector Location, FVector Extent)
	{
		auto* Body = NewObject<UBoxComponent>(Site);
		Body->SetupAttachment(Site->GetRootComponent());
		Body->SetRelativeTransform(FTransform(Location) * Frame);
		Body->SetBoxExtent(Extent);
		Body->SetCanEverAffectNavigation(false);
		Body->SetCollisionProfileName(TEXT("BlockAll"));
		Body->RegisterComponent();
	}

	void Prop(const TCHAR* Id, FVector Foot, float Height, float Yaw = 0.f)
	{
		auto* Mesh = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/WindmillValley/Meshes/SM_%s.SM_%s"),Id,Id));
		if (!Mesh || Mesh->GetBounds().BoxExtent.Z <= 1.) return;
		auto* Part = NewObject<UStaticMeshComponent>(Site);
		Part->SetupAttachment(Site->GetRootComponent());
		Part->SetStaticMesh(Mesh);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const FRotator Turn(0,Yaw,0);
		const double Scale = Height/(Mesh->GetBounds().BoxExtent.Z*2.);
		const auto Pivot = Mesh->GetBounds().Origin - FVector(0,0,Mesh->GetBounds().BoxExtent.Z);
		Part->SetRelativeTransform(FTransform(Turn,Foot-Turn.RotateVector(Pivot*Scale),FVector(Scale)));
		Part->RegisterComponent();
	}

	void Cottage()
	{
		// Storybook cottage centered at origin, 900 (X) x 750 (Y), eaves z=350, ridge along X, front -X
		// Foundation and stone plinth
		B(FVector(-40, 0, 25), FVector(980, 830, 50), 5);
		B(FVector(-40, 0, 55), FVector(940, 790, 60), 5);
		// Walls: ivory plaster body
		B(FVector(-40, 0, 205), FVector(900, 750, 300), 2);
		// Ground floor dark oak sill band and corner posts
		B(FVector(-40, 0, 72), FVector(910, 760, 30), 0);
		B(FVector(-490, -375, 205), FVector(40, 40, 300), 0);
		B(FVector(-490, 375, 205), FVector(40, 40, 300), 0);
		B(FVector(410, -375, 205), FVector(40, 40, 300), 0);
		B(FVector(410, 375, 205), FVector(40, 40, 300), 0);
		// Front (-X) Tudor framing: horizontal beams and diagonal braces
		B(FVector(-492, 0, 330), FVector(30, 760, 34), 0);
		B(FVector(-492, 0, 190), FVector(30, 760, 30), 0);
		B(FVector(-492, -200, 265), FVector(30, 26, 140), 0);
		B(FVector(-492, 200, 265), FVector(30, 26, 140), 0);
		B(FVector(-492, -290, 260), FVector(30, 24, 170), 0, FRotator(0, 0, 26));
		B(FVector(-492, 290, 260), FVector(30, 24, 170), 0, FRotator(0, 0, -26));
		// Front door: dark oak frame, golden timber door, stone step, iron handle
		B(FVector(-496, 0, 150), FVector(26, 190, 260), 0);
		B(FVector(-500, 0, 145), FVector(24, 150, 230), 1);
		B(FVector(-505, 0, 145), FVector(24, 12, 230), 0);
		B(FVector(-512, -40, 60), FVector(80, 240, 30), 5);
		S(FVector(-510, 55, 150), FVector(22, 22, 22), 0);
		// Front glowing windows (left and right), dark frames, timber shutters
		B(FVector(-494, -255, 250), FVector(26, 150, 150), 0);
		B(FVector(-500, -255, 250), FVector(20, 116, 116), 7);
		B(FVector(-496, -255, 250), FVector(24, 14, 120), 0);
		B(FVector(-496, -255, 250), FVector(24, 120, 14), 0);
		B(FVector(-494, 255, 250), FVector(26, 150, 150), 0);
		B(FVector(-500, 255, 250), FVector(20, 116, 116), 7);
		B(FVector(-496, 255, 250), FVector(24, 14, 120), 0);
		B(FVector(-496, 255, 250), FVector(24, 120, 14), 0);
		// Side (+Y) and (-Y) glowing windows
		B(FVector(-40, 380, 250), FVector(150, 26, 140), 0);
		B(FVector(-40, 385, 250), FVector(116, 20, 106), 7);
		B(FVector(-40, 382, 250), FVector(12, 24, 110), 0);
		B(FVector(-40, -380, 250), FVector(150, 26, 140), 0);
		B(FVector(-40, -385, 250), FVector(116, 20, 106), 7);
		B(FVector(-40, -382, 250), FVector(12, 24, 110), 0);
		// Rear (+X) storybook gable wall triangle
		B(FVector(410, 0, 430), FVector(120, 740, 120), 2);
		B(FVector(410, 0, 500), FVector(90, 520, 110), 2);
		B(FVector(410, 0, 560), FVector(60, 300, 100), 2);
		// Rear glowing window
		B(FVector(444, 0, 470), FVector(26, 120, 120), 0);
		B(FVector(450, 0, 470), FVector(20, 90, 90), 7);
		// Roof: two sloped slabs, eaves z=350, ridge along X, deep red tile
		B(FVector(-30, -230, 470), FVector(1060, 470, 30), 3, FRotator(0, 0, 26));
		B(FVector(-30, 230, 470), FVector(1060, 470, 30), 3, FRotator(0, 0, -26));
		// Roof ridge cap and eave trim
		B(FVector(-30, 0, 605), FVector(1080, 70, 34), 0);
		B(FVector(-30, -425, 352), FVector(1060, 34, 24), 0);
		B(FVector(-30, 425, 352), FVector(1060, 34, 24), 0);
		// Front gable infill under roof (timber triangle look) and roof-end boards
		B(FVector(-510, 0, 430), FVector(40, 300, 150), 0);
		B(FVector(-512, -175, 470), FVector(40, 40, 190), 0, FRotator(0, 0, 26));
		B(FVector(-512, 175, 470), FVector(40, 40, 190), 0, FRotator(0, 0, -26));
		// Brick chimney on rear roof slope
		B(FVector(160, 200, 560), FVector(120, 120, 340), 4);
		B(FVector(160, 200, 740), FVector(140, 140, 30), 0);
		B(FVector(160, 200, 770), FVector(90, 90, 30), 0);
		B(FVector(-40,0,404),FVector(902,546,116),2);
		B(FVector(-40,0,504),FVector(902,276,112),2);
		Solid(FVector(-40,0,180),FVector(456,377,182));
	}

	void Pines()
	{
		// Three layered stylized evergreen pines with shrubs and rocks
		// Center = FVector(0,0,0) ground z=0, height ~950cm

		// --- Pine A: tall classic layered (left, x=-320) ---
		Y(FVector(-320, 0, 60), FVector(70, 70, 120), 0);          // trunk dark oak
		K(FVector(-320, 0, 260), FVector(540, 540, 340), 8);       // lower fir cone
		K(FVector(-320, 0, 470), FVector(440, 440, 320), 8);       // mid cone
		K(FVector(-320, 0, 690), FVector(330, 330, 300), 8);       // upper cone
		K(FVector(-320, 0, 900), FVector(200, 200, 220), 8);       // tip cone

		// --- Pine B: broad short layered (right, x=300, y=40) ---
		Y(FVector(300, 40, 45), FVector(60, 60, 90), 0);            // trunk
		K(FVector(300, 40, 200), FVector(620, 620, 300), 8);       // wide lower
		K(FVector(300, 40, 390), FVector(480, 480, 280), 8);       // mid
		K(FVector(300, 40, 570), FVector(300, 300, 240), 8);       // top

		// --- Pine C: slim tall layered (back center, x=-40, y=280) ---
		Y(FVector(-40, 280, 55), FVector(60, 60, 110), 0);         // trunk
		K(FVector(-40, 280, 240), FVector(400, 400, 320), 8);      // lower
		K(FVector(-40, 280, 450), FVector(310, 310, 280), 8);      // mid
		K(FVector(-40, 280, 660), FVector(230, 230, 260), 8);      // upper
		K(FVector(-40, 280, 860), FVector(150, 150, 190), 8);      // tip

		// --- Low shrubs (sage grass) ---
		S(FVector(-560, 180, 70), FVector(220, 200, 140), 9);
		S(FVector(560, -160, 60), FVector(200, 180, 120), 9);
		S(FVector(120, -340, 55), FVector(180, 170, 110), 9);
		S(FVector(-200, -300, 50), FVector(160, 150, 100), 9);
		S(FVector(480, 320, 65), FVector(190, 180, 130), 9);

		// --- Rocks (cool stone) ---
		S(FVector(-420, -220, 45), FVector(160, 140, 90), 5);
		S(FVector(430, 180, 50), FVector(180, 150, 100), 5);
		S(FVector(-90, 420, 40), FVector(140, 130, 80), 5);
		S(FVector(260, -300, 35), FVector(120, 110, 70), 5);
		S(FVector(-600, 420, 55), FVector(150, 140, 110), 5);
		S(FVector(640, 60, 45), FVector(130, 120, 90), 5);
	}

	void Belfry()
	{
		// stone footing
		B(FVector(0,0,60),FVector(470,470,120),5);
		B(FVector(0,0,125),FVector(490,490,30),5);
		// corner footing posts
		for (int s=0;s<4;++s){int sx=(s&1)?1:-1;int sy=(s&2)?1:-1;
		 B(FVector(190*sx,190*sy,170),FVector(70,70,80),5);}
		// four main timber legs tapering up to chamber
		for (int s=0;s<4;++s){int sx=(s&1)?1:-1;int sy=(s&2)?1:-1;
		 Y(FVector(160*sx,160*sy,520),FVector(46,46,640),0);
		 Y(FVector(150*sx,150*sy,950),FVector(40,40,520),0);}
		// horizontal ties at intervals
		for (int t=0;t<3;++t){float z=300+t*220;float hw=175-t*13;
		 B(FVector(0,hw,z),FVector(hw*2,26,26),1);B(FVector(0,-hw,z),FVector(hw*2,26,26),1);
		 B(FVector(hw,0,z),FVector(26,hw*2,26),1);B(FVector(-hw,0,z),FVector(26,hw*2,26),1);}
		// diagonal cross braces on each face
		for (int s=0;s<4;++s){
		 if(s==0){B(FVector(0,170,560),FVector(24,520,24),1,FRotator(0,0,35));B(FVector(0,170,560),FVector(24,520,24),1,FRotator(0,0,-35));}
		 if(s==1){B(FVector(0,-170,560),FVector(24,520,24),1,FRotator(0,0,35));B(FVector(0,-170,560),FVector(24,520,24),1,FRotator(0,0,-35));}
		 if(s==2){B(FVector(170,0,560),FVector(520,24,24),1,FRotator(0,0,35));B(FVector(170,0,560),FVector(520,24,24),1,FRotator(0,0,-35));}
		 if(s==3){B(FVector(-170,0,560),FVector(520,24,24),1,FRotator(0,0,35));B(FVector(-170,0,560),FVector(520,24,24),1,FRotator(0,0,-35));}
		 // upper chamber braces
		 if(s<2){float yy=(s==0)?150:-150;float zc=980;
		  B(FVector(0,yy,zc),FVector(20,300,20),1,FRotator(0,0,32));B(FVector(0,yy,zc),FVector(20,300,20),1,FRotator(0,0,-32));}
		 else{float xx=(s==2)?150:-150;float zc=980;
		  B(FVector(xx,0,zc),FVector(300,20,20),1,FRotator(0,0,32));B(FVector(xx,0,zc),FVector(300,20,20),1,FRotator(0,0,-32));}}
		// chamber floor
		B(FVector(0,0,1050),FVector(380,380,40),0);
		B(FVector(0,0,1075),FVector(400,400,14),1);
		// chamber corner posts
		for (int s=0;s<4;++s){int sx=(s&1)?1:-1;int sy=(s&2)?1:-1;
		 B(FVector(170*sx,170*sy,1180),FVector(36,36,240),0);}
		// chamber railings
		for (int r=0;r<4;++r){bool xr=(r<2);int sg=(r&1)?1:-1;
		 if(xr){B(FVector(0,178*sg,1110),FVector(360,22,22),1);B(FVector(0,178*sg,1170),FVector(360,22,22),1);}
		 else{B(FVector(178*sg,0,1110),FVector(22,360,22),1);B(FVector(178*sg,0,1170),FVector(22,360,22),1);}}
		// chamber warm light glow
		S(FVector(0,0,1230),FVector(120,120,120),7);
		// hanging bell from chamber roof beam
		B(FVector(0,0,1330),FVector(300,40,40),0);
		Y(FVector(0,0,1290),FVector(14,14,90),6);
		K(FVector(0,0,1235),FVector(70,70,80),6,FRotator(180,0,0));
		K(FVector(0,0,1200),FVector(60,60,50),7,FRotator(180,0,0));
		// roof eaves (unlit chamber open section)
		B(FVector(0,0,1300),FVector(440,440,26),3);
		// steep pointed red roof - stacked tapering tiers
		int tiers=6;for(int t=0;t<tiers;++t){float f=float(t)/float(tiers-1);
		 float w=430*(1-f*0.92f);float y=1330+f*320;
		 B(FVector(0,0,y),FVector(w,w,90-f*30),3);}
		// roof ridge finial
		Y(FVector(0,0,1660),FVector(24,24,120),0);
		S(FVector(0,0,1740),FVector(44,44,44),7);
		// teal banner hanging from chamber
		B(FVector(200,0,1040),FVector(20,110,180),10);
		B(FVector(206,0,1130),FVector(14,120,20),1);
		K(FVector(200,0,940),FVector(40,110,60),10,FRotator(180,0,0));
		// banner pole
		Y(FVector(200,0,1090),FVector(16,16,220),0);
		Solid(FVector(0,0,450),FVector(214,214,451));
	}

	void Stall()
	{
		// Market stall: opening faces -X, footprint 260x180, height 265
		// Back counter and posts (X from -130 front to +130 back)
		B(FVector(105,0,45),FVector(40,160,90),0);          // back counter dark oak
		B(FVector(105,0,92),FVector(48,168,6),3);
		B(FVector(90,0,160),FVector(14,14,140),0);         // rear post center
		B(FVector(-95,-80,125),FVector(12,12,250),1);      // front-left post
		B(FVector(-95,80,125),FVector(12,12,250),1);       // front-right post
		B(FVector(90,-80,125),FVector(12,12,250),1);       // rear-left post
		B(FVector(90,80,125),FVector(12,12,250),1);        // rear-right post
		// Counter shelf for goods
		B(FVector(105,0,120),FVector(40,150,6),1);         // shelf plank
		// Striped canvas awning, teal/offwhite, pitched slightly down to front
		// 6 alternating strips across Y, each strip is a thin sloped cube
		for(int i=0;i<6;i++){
		  float y = -75.0f + i*30.0f;
		  int col = (i%2==0)?10:2;
		  B(FVector(-21,y,232),FVector(240,30,5),col,FRotator(12.0f,0,0));
		}
		// Front awning valance scallop edge
		B(FVector(-138,0,205),FVector(6,178,24),10);       // teal front trim
		B(FVector(-138,0,205),FVector(8,10,28),2);         // offwhite stripe accents
		B(FVector(-138,-55,205),FVector(8,10,28),2);
		B(FVector(-138,55,205),FVector(8,10,28),2);
		// Ridge beam and back canopy tie
		B(FVector(95,0,252),FVector(14,176,10),0);
		// Hanging warm lantern at front-left corner (glowing)
		B(FVector(-100,-78,215),FVector(4,4,18),0);
		S(FVector(-100,-78,200),FVector(18),7);
		// Two crates on the ground near front-right
		B(FVector(-70,55,22),FVector(44,44,44),1);         // crate 1
		B(FVector(-70,55,23),FVector(48,48,4),0);           // crate 1 rim
		B(FVector(-70,55,44),FVector(44,44,4),0);           // crate 1 lid
		B(FVector(-80,10,18),FVector(36,36,36),6);          // crate 2 charcoal
		B(FVector(-80,10,19),FVector(40,40,4),0);           // crate 2 rim
		// Small coal pile beside crates on the ground
		S(FVector(-55,15,10),FVector(40,34,20),6);          // base coal mound
		S(FVector(-60,5,22),FVector(22,20,16),6);           // upper coal
		S(FVector(-50,25,18),FVector(18,18,14),6);          // side coal
		// A few goods on counter shelf
		S(FVector(105,-40,132),FVector(20),4);              // terra pot
		S(FVector(105,0,130),FVector(24),4);                // terra pot
		S(FVector(105,42,132),FVector(18),7);               // warm glowing bottle

		// Ground dirt patch beneath the stall
		B(FVector(0,0,-2),FVector(250,175,4),11);
	}

public:
	explicit FHamlet(AActor* InSite) : Site(InSite) {}
	UInstancedStaticMeshComponent* WheatPart(int32 Index, bool Ear) const
	{
		return Groups.FindRef((Index + 1) * 64 + (Ear ? 3 * 16 + 14 : 1 * 16 + 9));
	}
	void Build(FVector Market, FVector Plot)
	{
		Frame = FTransform::Identity;
		B(FVector(8400,0,-9),FVector(25000,25000,21),9);
		B(FVector(8260,-152,-3), FVector(3480,554,12),11);
		B(FVector(8390,-317,-2.6), FVector(540,2640,12.2),11,FRotator(0,14,0));
		B(FVector(7590,320,-2.3), FVector(434,2270,12.4),11,FRotator(0,4,0));
		FRandomStream Dice(714);
		for (int I=0; I<150; ++I)
		{
			const float X = 6700.f + (I / 2) * 44.f + Dice.FRandRange(-3,3);
			const float Side = I % 2 ? 1.f : -1.f;
			Y(FVector(X, -150 + Side*Dice.FRandRange(255,303),4),FVector(37,34,4), I%3 ? 5 : 13);
		}
		for (int I=0; I<22; ++I)
		{
			const float A = I * .2856f;
			const float R = Dice.FRandRange(9200,11700);
			Prop(I % 2 ? TEXT("Rock_01") : TEXT("Rock_02"),
				FVector(8400+R*FMath::Cos(A), R*FMath::Sin(A),-1250),Dice.FRandRange(2400,4500),I*43);
		}
		for (int I=0; I<42; ++I)
		{
			const float A = I*.1496f;
			const float R = Dice.FRandRange(3300,5600);
			Prop(I%2 ? TEXT("Tree_01") : TEXT("Tree_02"),FVector(8500+R*FMath::Cos(A),R*FMath::Sin(A),-10),Dice.FRandRange(750,1650),I*51);
		}
		for (int Side : {-1,1})
		{
			for (int I=0; I<5; ++I)
				Prop(I%2 ? TEXT("Tree_03") : TEXT("Tree_04"),FVector(6270+I*1060,Side * 1610,-5),Dice.FRandRange(630,1050),I*32);
			Prop(TEXT("Fence_01"),FVector(7520,Side*1360,0),104,90);
			Prop(TEXT("Cart"),FVector(8490, Side*1330,0),160,80);
		}
		Prop(TEXT("Windmill"),FVector(11400,-570,0),1800,180);
		Prop(TEXT("Scarecrow"),FVector(7550,1190,0),235,-90);
		Prop(TEXT("Barrel"),FVector(8680,-1020,0),106);
		Prop(TEXT("Postemail"),FVector(7870,-960,0),170,30);
		for (int I=0; I<4; ++I)
		{
			for (int Side : {-1,1})
			{
				Frame = FTransform(FRotator(0,Side*90 + Dice.FRandRange(-6,6),0),FVector(6760 + I*1050,Side * (I%2 ? 2240 : 2030),0));
				Cottage();
			}
		}
		for (int Side : {-1,1})
		{
			Frame = FTransform(FRotator(0,0,0),FVector(10340,Side*1220,0));
			Cottage();
			Frame = FTransform(FRotator(0,-Side*18,0),FVector(6270,Side*1050,0),FVector(.82));
			Pines();
		}
		Frame = FTransform(FRotator(0,180,0),FVector(10420,520,0));
		Belfry();
		Frame = FTransform(Market);
		Stall();
		Frame = FTransform(Plot);
		B(FVector(0,0,4),FVector(320,320,9),0);
		for (int Row=-6; Row<=6; ++Row)
			for (int Col=-6; Col<=6; ++Col)
			{
				const FVector At(Row*23,Col*23, 0);
				PlotGroup = 1 + (Row < -2 ? 0 : Row > 2 ? 6 : 3) + (Col < -2 ? 0 : Col > 2 ? 2 : 1);
				Y(At + FVector(0,0,39), FVector(7,7,75),9);
				S(At + FVector(0,0,81+Dice.FRandRange(-12,14)), FVector(13,15,56),14);
			}
		PlotGroup = 0;
		for (int D : {-1,1})
			B(FVector(D*160,0,24),FVector(9,335,44),1);
	}
};
}

void UEmberwatchSubsystem::CutWheat(const FVector& At)
{
	// A visual consequence of a committed harvest. Inventory remains authoritative.
	const FVector Offset = At - Field;
	int Best = 0;
	double Least = TNumericLimits<double>::Max();
	for (int I=0; I<9; ++I)
	{
		const FVector Center((I/3-1)*104.,(I%3-1)*104.,0);
		const float Age = Elapsed - WheatPatches[I].CutAt;
		const double Cost = FVector::Dist2D(Offset,Center) + 5.*FMath::Max(0.f,90.f-Age);
		if (Cost < Least) { Best = I; Least = Cost; }
	}
	WheatPatches[Best].CutAt = Elapsed;
	GrowWheat();
}

void UEmberwatchSubsystem::GrowWheat()
{
	for (auto& Patch : WheatPatches)
	{
		if (Patch.CutAt < 0.f) continue;
		const float Age = Elapsed - Patch.CutAt;
		const float Height = .19f + .81f * FMath::SmoothStep(18.f,90.f,Age);
		if (Patch.Stalks.IsValid()) Patch.Stalks->SetRelativeScale3D(FVector(1,1,Height));
		if (Patch.Ears.IsValid())
		{
			Patch.Ears->SetRelativeScale3D(FVector(1,1,Height));
			Patch.Ears->SetVisibility(Age >= 62.f);
		}
		if (Age >= 90.f) Patch.CutAt = -1000.f;
	}
}

void UEmberwatchSubsystem::BuildVillage(AActor* Site)
{
	FHamlet Hamlet(Site);
	Hamlet.Build(Depot,Field);
	for (int I=0; I<UE_ARRAY_COUNT(WheatPatches); ++I)
	{
		WheatPatches[I].Stalks = Hamlet.WheatPart(I,false);
		WheatPatches[I].Ears = Hamlet.WheatPart(I,true);
	}
	auto* Bounce = NewObject<UDirectionalLightComponent>(Site);
	Bounce->SetupAttachment(Site->GetRootComponent());
	Bounce->SetMobility(EComponentMobility::Movable);
	Bounce->SetCastShadows(false);
	Bounce->SetForwardShadingPriority(0);
	Bounce->SetLightColor(FLinearColor(.38f,.56f,1.f));
	Bounce->SetRelativeRotation(FRotator(-53, 32, 0));
	Bounce->SetIntensity(2.6f);
	Bounce->RegisterComponent();
	Fill = Bounce;
	for (const FVector& At : {Depot,Field,FVector(7190,-400,0),FVector(9700,530,0),FVector(9920,-1250,0)})
	{
		auto* Lamp = NewObject<UPointLightComponent>(Site);
		Lamp->SetupAttachment(Site->GetRootComponent());
		Lamp->SetRelativeLocation(At + FVector(-140,0,275));
		Lamp->SetLightColor(FLinearColor(1.f,.59f,.26f));
		Lamp->SetIntensity(11500.f);
		Lamp->SetAttenuationRadius(860.f);
		Lamp->SetCastShadows(false);
		Lamp->RegisterComponent();
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		auto* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!Light || Light->Mobility != EComponentMobility::Movable) continue;
		Light->SetForwardShadingPriority(10);
		Sun = Light;
		SunPower = Light->Intensity;
		break;
	}
}

void UEmberwatchSubsystem::MoveSun(float Hour)
{
	if (!Sun.IsValid()) return;
	const float Arc = FMath::Sin((Hour - 6.f)*PI/12.f);
	if (Fill.IsValid()) Fill->SetIntensity(SunPower * (Arc > .18f ? .21f : .32f));
	Sun->SetWorldRotation(FRotator(-FMath::Max(6.f,Arc*43.f + 26.f),Hour*15.f-80.f,0));
	Sun->SetIntensity(SunPower * FMath::Clamp(Arc + .32f,.18f,1.f));
	Sun->SetLightColor(Arc < -.15f ? FLinearColor(.48f,.59f,1.f) : Arc < .3f ? FLinearColor(1.f,.52f,.24f) : FLinearColor(1.f,.91f,.77f));
}

void UEmberwatchSubsystem::UpdateCargo(APawn* Pawn, const Village::FPerson& Person, TWeakObjectPtr<UStaticMeshComponent>& Cargo, int32& Appearance)
{
	const int32 Kind = Person.Fuel ? 1 : Person.Grain ? 2 : Person.Ore ? 3 : 0;
	if (Kind == Appearance && (!Kind || (Cargo.IsValid() && Cargo->GetOwner() == Pawn))) return;
	Appearance = Kind;
	if (!Kind)
	{
		if (Cargo.IsValid()) Cargo->SetVisibility(false);
		return;
	}
	if (!Cargo.IsValid() || Cargo->GetOwner() != Pawn)
	{
		auto* Item = NewObject<UStaticMeshComponent>(Pawn);
		Item->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		Item->SetupAttachment(Pawn->GetRootComponent());
		Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Item->SetCanEverAffectNavigation(false);
		Item->SetRelativeLocation(FVector(-25,0,26));
		Item->SetRelativeScale3D(FVector(.34,.43,.5));
		Item->RegisterComponent();
		Cargo = Item;
	}
	Cargo->SetVisibility(true);
	if (auto* Mat = Cargo->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
		Mat->SetVectorParameterValue(TEXT("Color"), Kind == 1 ? FLinearColor(.085f,.045f,.021f) :
			Kind == 2 ? FLinearColor(.85f,.47f,.053f) : FLinearColor(.14f,.19f,.23f));
}
