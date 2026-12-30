#include "HospitalRoom.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "HallShapes.h"

namespace WardArt
{
    using HallShapes::Slab;
    using HallShapes::Quad;
    using HallShapes::Turned;

    const FLinearColor Plaster(.76f,.753f,.694f), Enamel(.84f,.855f,.79f), Teal(.12f,.35f,.34f);
    const FLinearColor Vinyl(.31f,.44f,.45f), Wood(.52f,.288f,.133f), Rubber(.04f,.051f,.06f);
    const FLinearColor Metal(.46f,.51f,.51f), Linen(.87f,.89f,.91f), Navy(.048f,.09f,.15f);
    const FLinearColor Amber(1,.55f,.17f,.8f), Ice(.22f,.92f,.94f,.6f);

    // Batch each finish into one mesh. Collision uses a few simple boxes instead.
    struct FSet
    {
        FShape Painted, Lit;

        void Rod(FVector A, FVector B, float R, FLinearColor C)
        {
            Painted.Tube({A,B}, {R,R}, 12, C, 0);
        }

        // Rounded edge cushions with stitched piping and a central depression.
        void Cushion(FVector C, FVector H, float Dip, FLinearColor Shade)
        {
            const auto P = [&](int32 I, int32 J)
            {
                const float A = I * UE_TWO_PI / 36;
                const float Lat = (J - 5) * UE_PI / 10;
                const auto Soft = [](float T) { return FMath::Sign(T) * FMath::Pow(FMath::Abs(T), .43f); };
                const float R = J == 0 || J == 10 ? 0 : Soft(FMath::Cos(Lat));
                return C + FVector(H.X * R * Soft(FMath::Cos(A)), H.Y * R * Soft(FMath::Sin(A)),
                                   H.Z * Soft(FMath::Sin(Lat)) - (J > 5 ? Dip * (1 - R * R) : 0));
            };
            TArray<FVector> Seam;
            TArray<float> Thickness;
            for (int32 I = 0; I < 36; ++I)
            {
                for (int32 J = 0; J < 10; ++J)
                {
                    const FVector A = P(I,J), B = P(I+1,J), D = P(I,J+1), E = P(I+1,J+1);
                    const FVector Out = (A+B+D+E)*.25 - C;
                    if (J > 0) Painted.Tri(A,B,E,Out,Shade,0,0,0);
                    if (J < 9) Painted.Tri(A,D,E,Out,Shade,0,0,0);
                }
                Seam.Add(P(I,5));
                Thickness.Add(.35f);
            }
            Seam.Add(P(0,5));
            Thickness.Add(.35f);
            Painted.Tube(Seam,Thickness,6,Shade*.69f,0);
        }

        void Shell()
        {
            // Flush, continuous floor under both the hall and the open threshold.
            Slab(Painted,{-20,0,-7},{337,300,6},Vinyl);
            for (int32 X = -7; X < 7; ++X)
                for (int32 Y = -6; Y < 6; ++Y)
                    Slab(Painted,{25.+50*X,25.+50*Y,-.5},{24.94,24.94,.5},
                        FLinearColor(.55f,.59f,.572f) * ((X+Y)%2 ? 1.f : .964f));
            Slab(Painted,{355,0,158},{5,300,158},Plaster);
            Slab(Painted,{0,305,158},{350,5,158},Plaster);
            Slab(Painted,{0,-305,44},{350,5,44},Plaster);
            Slab(Painted,{0,-305,294},{350,5,21},Plaster);
            for (const int32 S : {-1,1})
            {
                Slab(Painted,{S*279.,-305,180.5},{71,5,92.5},Plaster);
                Slab(Painted,{0,S*298.,6},{350,2,6},Vinyl);
                Slab(Painted,{0,S*298.,80},{350,2,4},Wood);
                Slab(Painted,{0,S*298.,76},{350,2,1},Rubber);
            }
            Slab(Painted,{348,0,6},{2,300,6},Vinyl);
            // A rail for utilities and an oak inset behind the bed.
            for (int32 I = -5; I <= 5; ++I)
                Slab(Painted,{348,25.+I*25,128},{2,12.36,117}, Wood*(.85f+.06f*(I%3)));
            for (const int32 H : {118,156})
            {
                Slab(Painted,{340,25.,double(H)},{6,136,9},Enamel);
                for (const int32 I : {-2,-1,0,1,2})
                {
                    Slab(Painted,{333,25.+I*48,double(H)},{1,8,6},Vinyl);
                    for (const int32 K : {-1,1})
                        Slab(Painted,{331.8,25.+I*48+K*3,double(H)},{.3,1,2},Rubber);
                }
            }
            Slab(Painted,{340,25,215},{10,122,6},Enamel);
            Slab(Lit,{339,25,221.5},{8,119,.6},Amber);
            // Privacy curtain, folded away on the far wall.
            Rod({-300,254,299},{317,254,299},1.5f,Metal);
            for (int32 I = 0; I < 54; ++I)
            {
                const auto Fold = [](int32 N, double H)
                {
                    return FVector(142 + N * (2.6 + .5 * (1 - H / 300)), 255 + FMath::Cos(N*UE_HALF_PI)*10, H);
                };
                const auto Panel = [&](double A, double B, FLinearColor Color)
                {
                    const FVector P = Fold(I,A), Q = Fold(I+1,A), U = Fold(I+1,B), V = Fold(I,B);
                    Quad(Painted,P,Q,U,V,FVector(0,-1,0),Color);
                    Quad(Painted,P,Q,U,V,FVector(0,1,0),Color);
                };
                Panel(20,172,Vinyl); Panel(172,177,Enamel); Panel(177,287,Teal);
                if (I % 4 == 0) Rod(Fold(I,287),Fold(I,299),.4f,Metal);
            }
            // Acoustic tiles, ceiling lights, ventilation grille.
            Slab(Painted,{0,0,318},{350,300,3},Plaster);
            for (int32 I = -5; I <= 5; ++I) Slab(Painted,{60.*I,0,314.8},{.65,300,.3},Metal);
            for (int32 I = -2; I <= 2; ++I) Slab(Painted,{0,120.*I,314.8},{350,.65,.3},Metal);
            for (int32 I = -8; I <= 8; ++I) Slab(Painted,{-210,60.+I*3,314},{23,.65,.5},Rubber);
        }

        void Hall()
        {
            Slab(Painted,{-355,117.5,157.5},{5,182.5,157.5},Plaster);
            Slab(Painted,{-355,-252.5,157.5},{5,47.5,157.5},Plaster);
            Slab(Painted,{-355,-135,272.5},{5,70,42.5},Plaster);
            for (const int32 S : {-1,1})
                Slab(Painted,{-355,-135.+72*S,115},{8,3,115},Teal);
            Slab(Painted,{-355,-135,231},{8,75,3},Teal);
            Slab(Painted,{-347,-135,.1},{13,68,.1},Metal);
            Slab(Painted,{-480,0,-6},{130,740,6},Vinyl);
            Slab(Painted,{-605,0,157.5},{5,740,157.5},Plaster);
            Slab(Painted,{-598,0,44},{2,740,44},Teal);
            Slab(Painted,{-593,0,90},{5,740,5},Wood);
            Slab(Painted,{-480,0,319},{130,740,4},Plaster);
            for (const int32 S : {-1,1}) Slab(Painted,{-480,740.*S,158},{130,4,158},Teal);
            for (int32 I = -2; I <= 2; ++I)
            {
                Slab(Lit,{-480,I*280.,313},{30,60,2},FLinearColor(.9f,1,1,1));
                const double Y = I*280.+15;
                Slab(Painted,{-590,Y,115},{4,70,115},Enamel);
                Slab(Painted,{-585,Y,111},{2,64,111},Wood);
                Slab(Painted,{-582,Y,168},{1.5,24,32},Rubber);
                Slab(Lit,{-580,Y,168},{1,21,29},FLinearColor(.58f,.76f,.9f,.24f));
                Rod({-578,Y+52,100},{-578,Y+34,100},1.8f,Metal);
            }
        }

        void Window()
        {
            Slab(Painted,{0,-292,87},{213,11,3},Wood);
            Slab(Painted,{0,-295,272},{213,5,5},Enamel);
            // Cold blue dusk between the blind slats, dotted with distant windows.
            Slab(Lit,{0,-326,180},{260,2,119},FLinearColor(.16f,.265f,.46f,.64f));
            FRandomStream R(281);
            for (int32 I = -7; I <= 7; ++I)
            {
                const double H = R.FRandRange(35,99);
                Slab(Lit,{31.*I,-315,77+H*.5},{15,1,H*.5},FLinearColor(.045f,.084f,.144f,.61f));
                for (int32 J = 0; J < 4; ++J)
                    for (double Z = 94; Z < 72+H; Z += 9)
                        if (R.FRand() < .23f)
                            Slab(Lit,{31.*I+6*J-9,-313,Z},{1.6,.5,2.6},FLinearColor(1,.75f,.38f,.34f));
            }
            for (int32 I = -2; I <= 2; ++I)
                Slab(Painted,{104.*I,-298,180},{2,4,91},Enamel);
            for (int32 I = 0; I < 24; ++I)
            {
                const double Z = 96+I*7.2;
                Quad(Painted,{-207,-300,Z-1.8},{207,-300,Z-1.8},{207,-292,Z+1.8},{-207,-292,Z+1.8},
                     FVector(0,1,-1),Vinyl);
            }
            for (int32 I = -3; I <= 3; ++I) Rod({60.*I,-291,96},{60.*I,-291,267},.32f,Metal);
        }

        void Bed()
        {
            for (const double X : {-34.,128.})
                for (const double Y : {-13.,63.})
                {
                    const FVector At(X,Y,0);
                    Rod(At+FVector(0,-3,7),At+FVector(0,3,7),7, Rubber);
                    Rod(At+FVector(0,-3.4,7),At+FVector(0,3.4,7),4, Metal);
                    Rod(At+FVector(0,0,10),At+FVector(0,0,20),3, Enamel);
                }
            Slab(Painted,{47,25,19},{93,43,4},Rubber);
            for (const double X : {6.,88.})
            {
                Slab(Painted,{X,25,31},{17,28,10},Vinyl);
                Slab(Painted,{X,25,46},{15,26,7},Metal);
            }
            Slab(Painted,{47,25,56},{110,49,4},Enamel);
            Slab(Painted,{47,25,60},{108,48,1},Teal);
            Cushion({47,25,68},{106,48,8},0,Linen);
            Cushion({128,25,81.5},{25,34,5.5},0,Linen);
            for (const double X : {-63.,158.})
            {
                Slab(Painted,{X,25,66},{2,50,17},Enamel);
                Slab(Painted,{X+(X<0?-2.25:2.25),25,69},{.45,42,9},Teal);
                for (const double Y : {-20.,70.}) Rod({X,Y,82},{X,Y,89},2,Enamel);
                Rod({X,-20,89},{X,70,89},2,Enamel);
            }
            // The rail beside the visitor is lowered to reach Carl's hand.
            for (const double Y : {-24.,74.})
            {
                const double Top = Y < 0 ? 68 : 93;
                for (const double X : {-14.,89.})
                {
                    for (const double U : {-40.,40.}) Rod({X+U,Y,54},{X+U,Y,Top},1.5f,Metal);
                    Rod({X-40,Y,Top},{X+40,Y,Top},2,Enamel);
                    Slab(Painted,{X,Y,Top-10},{40,1.5,4},Enamel);
                    Slab(Painted,{X,Y-1.8,Top-10},{10,.4,3},Vinyl);
                    for (int32 I = -2; I <= 2; ++I) Slab(Painted,{X+I*3.7,Y-2.4,Top-10},{1.2,.25,1.2},Enamel);
                }
            }
        }

        void Equipment()
        {
            // Monitor above a rolling ventilator, seen obliquely from the foot.
            Slab(Painted,{217,54,12},{22,24,4},Rubber);
            Slab(Painted,{217,54,56},{10,10,40},Metal);
            Slab(Painted,{217,54,105},{22,26,19},Enamel);
            Slab(Painted,{194,54,105},{1,24,17},Teal);
            for (int32 I = -2; I <= 2; ++I)
                Rod({193,54.+I*9,104},{190,54.+I*9,104},3,Enamel);
            Rod({217,54,124},{217,54,149},6,Metal);
            Slab(Painted,{209,54,153},{8,27,21},Enamel);
            Slab(Painted,{200,54,153},{1,25,19},Rubber);
            Slab(Painted,{198.75,51,153},{.3,20,17},FLinearColor(.014f,.02f,.037f));
            for (int32 I = 0; I < 6; ++I)
                Slab(Lit,{198.5,76,138.+I*5.7},{.55,1.2,1.2},I ? Ice : Amber);
            for (int32 Row = 0; Row < 3; ++Row)
            {
                // Decorative instrument traces. No player health information here.
                const auto Trace = [&](int32 I)
                {
                    const double T = FMath::Fmod(I * .1, 3.);
                    const double V = Row == 0 ? FMath::Exp(-FMath::Square((T-.42)*7))*6 - FMath::Exp(-FMath::Square((T-.62)*7))*2 :
                        Row == 1 ? FMath::Sin(T*UE_TWO_PI/3)*1.8 : FMath::Exp(-FMath::Square((T-1.4)*1.5))*3.5;
                    return FVector(198,33+I*.38,162-Row*10+V);
                };
                for (int32 I = 0; I < 92; ++I)
                {
                    const FVector A = Trace(I), B = Trace(I+1), Up(0,0,.35);
                    Quad(Lit,A,B,B+Up,A+Up,FVector(-1,0,0),Row == 1 ? Amber : Ice);
                }
            }
            // Circuit curls beside the pillow. Keep the visitor side free.
            for (const double K : {0.,4.})
            {
                const FVector P(132,43+K,109);
                Painted.Tube({{192,63+K,104},{181,64+K,102},{162,61+K,115},{145,53+K,115},P,{125,36,105}},
                             {1.5f,1.5f,1.4f,1.4f,1.2f,.9f},12,K ? Linen : Vinyl,0);
            }
            Rod({125,36,105},{122,33,104},1.5f,Teal);
            // IV pole, bag, hanger, drip chamber and line at the far rail.
            Rod({32,84,4},{32,84,194},1.2f,Metal);
            for (int32 I = 0; I < 5; ++I)
            {
                const FVector End = FVector(32,84,4)+HallShapes::Round(72.f*I,14,0);
                Rod({32,84,5},End,1.4f,Metal);
                Rod(End,End-FVector(0,0,4),2,Rubber);
            }
            Rod({19,84,192},{45,84,192},.8f,Metal);
            Rod({20,84,192},{20,84,185},.5f,Metal);
            Cushion({20,84,174},{6,2,12},0,Enamel);
            Slab(Painted,{20,81.9,175},{4,.25,3},Linen);
            Slab(Painted,{20,81.6,176.5},{3,.2,.6},Teal);
            Rod({20,84,162},{20,84,155},1,Vinyl);
            Painted.Tube({{20,84,155},{20,84,118},{27,84,90},{34,79,76},{51,69,78}},{.28f,.28f,.28f,.28f,.28f},6,Enamel,0);
        }

        void Visitor()
        {
            for (const double X : {74.,126.})
            {
                for (const double Y : {-137.,-90.}) Rod({X,Y,0},{X,Y,65},1.6f,Metal);
                Rod({X,-137,65},{X,-90,65},2,Wood);
                Slab(Painted,{X,-113.5,67},{4,26,1.4},Wood);
                Rod({X,-137,65},{X,-141,95},2,Wood);
            }
            Cushion({100,-113,40},{26,26,7},3,Teal);
            Cushion({100,-139,73},{25,5,23},1,Teal);
            // Visitor's table. The top is reserved for the researchers' consent paper.
            Slab(Painted,{175,-121,78},{28,22,2},Wood);
            Slab(Painted,{175,-121,48},{26,20,28},Enamel);
            Slab(Painted,{175,-121,14},{24,19,6},Vinyl);
            for (int32 I = 0; I < 3; ++I)
            {
                const double Z = 29+I*18;
                Slab(Painted,{148,-121,Z},{1,19,8.6},Wood);
                Rod({144,-128,Z+3},{144,-114,Z+3},.9f,Metal);
            }
            // Cup left by the window, second cup untouched, folded newspaper.
            for (const double X : {-84.,-61.})
            {
                Turned(Painted,{X,-293,90},{{0,3.3f},{11,4.5f},{11,4},{1,3}},20,Enamel);
                Turned(Painted,{X,-293,90},{{3,3.6f},{8,4.2f}},20,Teal);
                if (X < -70) Turned(Painted,{X,-293,90},{{10,4.7f},{12,4.7f},{12,0}},20,Rubber);
            }
            Slab(Painted,{96,-292,90.6},{16,9,.55},Linen);
            for (int32 I = 0; I < 5; ++I)
                for (const double X : {88.,103.})
                    Slab(Painted,{X,-288.-2*I,91.19},{6,.23,.03},Metal);
        }
    };

    FShape Coat(bool bSeated)
    {
        FShape Cloth;
        auto Fold = [bSeated](int32 U, int32 V)
        {
            const double T = V / 16.;
            const double W = U / 22.;
            const double F = 1.4*FMath::Sin(26*W+T*2) + .7*FMath::Cos(47*W-T);
            if (bSeated) return FVector(77+46*W,-121+50*T,56+F+6*FMath::Sin(W*UE_PI)-25*FMath::Pow(T,7.));
            return FVector(81+38*W,-131-18*FMath::Min(1.,T*3.)+F,89+8*FMath::Sin(FMath::Min(T*3.,1.)*UE_PI)-56*FMath::Max(0.,T-.26));
        };
        for (int32 I = 0; I < 22; ++I)
            for (int32 J = 0; J < 16; ++J)
            {
                const FVector A=Fold(I,J), B=Fold(I+1,J), C=Fold(I+1,J+1), D=Fold(I,J+1);
                const FLinearColor Shade = (J == 15 || I == 10) ? Rubber : Navy;
                Quad(Cloth,A,B,C,D,FVector::UpVector,Shade);
                Quad(Cloth,A,B,C,D,FVector::DownVector,Shade);
            }
        return Cloth;
    }
}

AHospitalRoom::AHospitalRoom()
{
    PrimaryActorTick.bCanEverTick = false;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AHospitalRoom::BeginPlay()
{
    Super::BeginPlay();
    using namespace WardArt;

    const auto Mesh = [&](const FShape& Shape, const TCHAR* Path = TEXT("/Game/Verdant/M_Ground.M_Ground"))
    {
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(RootComponent);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Shape.Build(this));
        Part->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,Path));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        return Part;
    };
    const auto Block = [&](FVector At, FVector Half)
    {
        UBoxComponent* Volume = NewObject<UBoxComponent>(this);
        Volume->SetupAttachment(RootComponent);
        Volume->SetBoxExtent(Half);
        Volume->SetRelativeLocation(At);
        Volume->SetCollisionProfileName(TEXT("BlockAll"));
        Volume->RegisterComponent();
    };
    Block({-125,0,-10},{475,740,10});
    Block({355,0,158},{5,300,158});
    Block({0,305,158},{350,5,158});
    Block({0,-305,158},{350,5,158});
    Block({-355,117.5,158},{5,182.5,158});
    Block({-355,-252.5,158},{5,47.5,158});
    Block({-605,0,158},{5,740,158});
    Block({47.5,25,38},{112.5,51,38});
    Block({217,54,76},{26,28,76});
    Block({175,-121,40},{28,22,40});
    Block({214,255,140},{77,11,140});
    Block({335,25,105},{5,140,105});

    FSet Ward;
    Ward.Shell();
    Ward.Hall();
    Ward.Window();
    Ward.Bed();
    Ward.Equipment();
    Ward.Visitor();
    Mesh(Ward.Painted);
    Mesh(Ward.Lit,TEXT("/Game/Verdant/M_Tool.M_Tool"));
    Hanging = Mesh(Coat(false));
    Lap = Mesh(Coat(true));
    Seated(false);

    // An open sliding door parks out of sight on the corridor side of the wall.
    FShape Panel;
    Slab(Panel,{0,0,114},{2,70,114},Wood);
    Slab(Panel,{0,0,16},{2.4,69,16},Metal);
    for (const double S : {-1.,1.})
    {
        Slab(Panel,{2.6*S,0,156},{.7,32,37},Enamel);
        Slab(Panel,{3.6*S,0,156},{.6,29,34},Vinyl);
        Panel.Tube({{3*S,-57,90},{9*S,-57,92},{9*S,-57,122},{3*S,-57,124}},
                   {1.3f,1.3f,1.3f,1.3f},12,Metal,0);
    }
    Door = Mesh(Panel);
    CloseDoor(0);
    FShape Mirrors;
    for (const double S : {-1.,1.})
    {
        TArray<FVector> Loop;
        TArray<float> R;
        for (int32 I = 0; I <= 64; ++I)
        {
            const double U = I*UE_TWO_PI/64;
            Loop.Add(FVector(S*14+23*FMath::Cos(U),0,S*5+26*FMath::Sin(U)));
            R.Add(.42f);
        }
        Mirrors.Tube(Loop,R,6,FLinearColor(.22f,.58f,.72f),0);
    }
    Reflection = Mesh(Mirrors,TEXT("/Game/Verdant/M_Rings.M_Rings"));
    Reflection->SetCastShadow(false);
    Reflection->SetRelativeLocation({147,-291,161});

    FShape Lenses;
    for (const double X : {-90.,90.}) Slab(Lenses,{X,60,313},{27,56,.9},FLinearColor(.9f,1,1,1));
    Diffusers = Mesh(Lenses,TEXT("/Game/Verdant/M_Tool.M_Tool"));
    const auto Lamp = [&](FVector At, FLinearColor Tint, float Cd, float Radius)
    {
        UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(RootComponent);
        Light->SetRelativeLocation(At);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetLightColor(Tint);
        Light->SetIntensity(Cd);
        Light->SetSourceRadius(24);
        Light->SetAttenuationRadius(Radius);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
        return Light;
    };
    // A single shadow-casting area light through the blinds. Keep other lights cheap.
    WindowLight = NewObject<URectLightComponent>(this);
    WindowLight->SetupAttachment(RootComponent);
    WindowLight->SetRelativeLocation({92,-308,215});
    WindowLight->SetRelativeRotation(FRotator(-12,90,0));
    WindowLight->SetMobility(EComponentMobility::Movable);
    WindowLight->SetIntensityUnits(ELightUnits::Candelas);
    WindowLight->SetSourceWidth(125);
    WindowLight->SetSourceHeight(80);
    WindowLight->SetAttenuationRadius(850);
    WindowLight->SetLightColor(FLinearColor(.56f,.74f,1));
    WindowLight->SetCastShadows(true);
    WindowLight->RegisterComponent();
    CeilingLight = Lamp({-40,32,292},FLinearColor(.94f,1,1),122,660);
    Lamp({272,84,223},FLinearColor(1,.60f,.33f),58,460);
    Lamp({-487,-138,227},FLinearColor(.8f,.9f,1),95,355);
    Lamp({177,45,147},FLinearColor(.25f,.93f,1),2,139);
    Present(0);
}

void AHospitalRoom::Present(float Fraction)
{
    if (!WindowLight) return;
    const float Night = FMath::SmoothStep(.12f,.96f,Fraction);
    const float Off = FMath::SmoothStep(.79f,.83f,Fraction);
    WindowLight->SetIntensity(FMath::Lerp(290.f,40.f,Night));
    CeilingLight->SetIntensity(FMath::Lerp(122.f,0.f,Off));
    Diffusers->SetVisibility(Off < .95f);
    Reflection->SetVisibility(Fraction >= .76f);
    if (Fraction >= .76f)
        Reflection->SetRelativeRotation(FRotator(0,0,(Fraction-.76f)*140));
}

void AHospitalRoom::Seated(bool bInChair)
{
    if (Hanging) Hanging->SetVisibility(!bInChair);
    if (Lap) Lap->SetVisibility(bInChair);
}

void AHospitalRoom::CloseDoor(float Amount)
{
    if (Door) Door->SetRelativeLocation({-366,FMath::Lerp(8.f,-135.f,FMath::Clamp(Amount,0.f,1.f)),0});
}
