#include "HospitalPeople.h"
#include "HallShapes.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace BedsideCast
{
    using V = FVector;
    using C = FLinearColor;
    using HallShapes::Slab;
    const C Skin(.71f,.43f,.31f), Hair(.068f,.041f,.027f), Ivory(.88f,.9f,.86f);
    const C Ink(.025f,.043f,.068f), Silver(.55f,.64f,.67f), Sea(.055f,.31f,.34f);
    const C Shirt(.39f,.62f,.69f), Sheet(.65f,.76f,.8f), Trim(.18f,.36f,.43f);

    float Ease(float T, float A, float B)
    {
        const float U = FMath::Clamp((T-A)/(B-A), 0.f, 1.f);
        return U*U*(3-2*U);
    }

    // A shared sampled surface with central-difference normals, including across
    // the seam of a closed profile. The grid also works for an open sheet.
    template<class Point>
    void Surface(FShape& S, int32 Columns, int32 Rows, C Shade, Point At, bool bClosed=true)
    {
        const int32 Stride = Columns+1;
        TArray<V> P, N;
        P.Reserve(Stride*(Rows+1));
        for (int32 J=0; J<=Rows; ++J)
            for (int32 I=0; I<=Columns; ++I)
                P.Add(At(float(I)/Columns,float(J)/Rows));
        N.Reserve(P.Num());
        for (int32 J=0; J<=Rows; ++J)
            for (int32 I=0; I<=Columns; ++I)
            {
                const int32 K = J*Stride+I;
                const V U = P[I<Columns? K+1 : bClosed? K-Columns+1 : K]
                          - P[I>0? K-1 : bClosed? K+Columns-1 : K];
                const V W = P[J<Rows? K+Stride : K] - P[J>0? K-Stride : K];
                N.Add((U^W).GetSafeNormal(UE_SMALL_NUMBER,V::UpVector));
            }
        for (int32 J=0; J<Rows; ++J)
            for (int32 I=0; I<Columns; ++I)
            {
                const int32 A = J*Stride+I, B = A+1, D = A+Stride, E = D+1;
                S.Smooth(P[A],P[B],P[D],N[A],N[B],N[D],Shade,0);
                S.Smooth(P[B],P[E],P[D],N[B],N[E],N[D],Shade,0);
            }
    }

    void Oval(FShape& S, V Centre, V Radius, C Shade, int32 Sides=14)
    {
        Surface(S,Sides,Sides/2,Shade,[&](float U,float W)
        {
            const float A = UE_TWO_PI*U, B = (W-.5f)*(UE_PI-.012f);
            return Centre + Radius*V(FMath::Cos(A)*FMath::Cos(B), FMath::Sin(A)*FMath::Cos(B), FMath::Sin(B));
        });
    }

    void Line(FShape& S,V A,V B,float R,C Shade)
    {
        S.Tube({A,B},{R,R},7,Shade,0);
    }

    float Bell(float Distance,float Width)
    {
        const float X = Distance/Width;
        return FMath::Exp(-X*X);
    }

    // All heads face along local X. Locate wrinkles, lashes and brows on the
    // same surface as the bridge of the nose, cheekbones and lower jaw.
    V Skull(float Angle,float Z)
    {
        const float U = FMath::Cos(Angle), W = FMath::Sin(Angle);
        const float R = FMath::Sqrt(FMath::Max(.0001f,1-Z*Z/144));
        const float Y = 7.9f*W*R*(.78f+.22f*Ease(Z,-10,-3));
        const float D = FMath::Abs(Y)-3.1f;
        const float Relief = 1.6f*Bell(Z+8,4.6f) + 1.55f*Bell(Z+10.4f,1.65f)
            + .58f*Bell(D-1,1.7f)*Bell(Z+2,1.6f) - .52f*Bell(D,1.65f)*Bell(Z-.2f,1.15f)
            + .47f*Bell(D,2.1f)*Bell(Z-2,1) + 1.1f*Bell(Y,.91f)*Bell(Z+1.45f,2.6f)
            + 1.1f*Bell(Y,1.08f)*Bell(Z+3.2f,.8f) + .34f*Bell(Y,2.6f)*Bell(Z+6.2f,1.5f);
        return V(U*9.65f*R + FMath::Max(0.f,U)*Relief, Y, Z);
    }

    FShape Face(bool bAsleep, bool bVale, C Flesh)
    {
        FShape S;
        const C Locks = bVale? C(.135f,.064f,.028f) : Hair;
        Surface(S,64,54,Flesh,[](float U,float W){return Skull(U*UE_TWO_PI,W*23.99f-11.995f);});
        const auto OnFace = [](float Y,float Z,float Height)
        {
            const float R = 7.9f*FMath::Sqrt(1-Z*Z/144)*(.78f+.22f*Ease(Z,-10,-3));
            return Skull(FMath::Asin(FMath::Clamp(Y/R,-1.f,1.f)),Z)+V(Height,0,0);
        };
        for (const int32 Side : {-1,1})
        {
            Oval(S,V(-.4,Side*7.7,-1),V(1.65,1,3.24),Flesh*.9f);
            Oval(S,V(.1,Side*8.43,-.9),V(1.05,.34,1.92),Flesh*.62f);
            Oval(S,OnFace(Side*.99f,-3.58f,.05f),V(.64,.73,.56),Flesh*.94f);
            Oval(S,OnFace(Side*.76f,-3.96f,.49f),V(.23,.31,.16),Hair);
            if (!bAsleep)
            {
                const V Eye = OnFace(Side*3.08f,.18f,0);
                Oval(S,Eye,V(.43,1.23,.48),Ivory*.74f);
                Oval(S,Eye+V(.4,0,0),V(.14,.42,.43),Hair);
                Oval(S,Eye+V(.54,-.13,.12),V(.06,.09,.09),Ivory,8);
            }
            for (int32 I=0; I<11; ++I)
            {
                const auto Detail = [&](float T,int32 Row)
                {
                    const float Sine = FMath::Sin(UE_PI*T);
                    const float Y = Side*(1.62f+3.32f*T);
                    if (Row==0) return OnFace(Y,.17f+(bAsleep? -.37f:.56f)*Sine,.14f);
                    if (Row==1) return OnFace(Y,-.6f-.59f*Sine,.06f);
                    return OnFace(Side*(1.1f+4.37f*T),1.83f+.55f*Sine-.22f*T,.085f);
                };
                for (int32 Row=0; Row<3; ++Row)
                    Line(S,Detail(I/11.f,Row),Detail((I+1)/11.f,Row),Row==0?.066f:Row==1?.045f:.22f-.012f*I,
                         Row==1? Flesh*.63f : Locks);
            }
            if (bAsleep)
                for (int32 I=0; I<3; ++I)
                    Line(S,OnFace(Side*4.86f,.03f,.07f),OnFace(Side*5.79f,.2f-.38f*I,.08f),.04f,Flesh*.66f);
        }
        for (int32 I=0; I<16; ++I)
        {
            const float Y = (I-8)*.3f;
            const float W = .23f*Bell(Y,1.69f);
            const auto Lip = [&](float L,float Offset)
            {
                return OnFace(L,-6.2f-.14f*Bell(L,.47f)-.23f*Bell(FMath::Abs(L)-2.5f,.8f)+Offset,.15f);
            };
            const C Rose = Flesh*C(.87f,.57f,.57f);
            Line(S,Lip(Y,W),Lip(Y+.3f,W),W+.04f,Rose);
            Line(S,Lip(Y,-W),Lip(Y+.3f,-W),W+.04f,Rose*1.16f);
            Line(S,Lip(Y,0),Lip(Y+.3f,0),.065f,Hair);
        }
        const auto Cap = [bAsleep](float U, float W)
        {
            const float A = UE_TWO_PI*U;
            const float Start = FMath::Lerp(-6.f,7.2f,Ease(FMath::Cos(A),-.43f,.72f)) + .36f*FMath::Sin(7*A);
            const float Thick = .18f+(.66f+.22f*FMath::Sin(5*A))*Ease(W,0,.32f);
            V P = Skull(A,FMath::Lerp(Start,11.995f,W));
            P += P.GetSafeNormal()*Thick;
            if (bAsleep) P.X = FMath::Max(P.X,-9.3);
            return P;
        };
        Surface(S,54,15,Locks,Cap);
        for (int32 I=0; I<62; ++I)
        {
            const float A = I/62.f;
            S.Tube({Cap(A,0),Cap(A+.012f,.19f),Cap(A+.037f,.52f),Cap(A+.064f,.72f)},
                   {.025f,.136f,.16f,.03f},5,I%7==0? Locks*2.2f: Locks*1.33f,0);
        }
        if (bVale) Oval(S,V(-8,0,6),V(5.7,5.9,5.7),Locks);
        return S;
    }

    // Fold over the blanket at the upper abdomen. The outer edges drop over
    // the mattress and the feet lift the cloth into two separate peaks.
    FShape Patient()
    {
        FShape S;
        Oval(S,V(111,25,91),V(12,7,7),Skin,22);
        Oval(S,V(83,25,86),V(32,21,12),Shirt,30);
        for (int32 Side : {-1,1})
        {
            Oval(S,V(96,25+Side*18,86),V(13,9,9),Shirt,20);
            S.Tube({V(98,25+Side*17,86),V(84,25+Side*24,85),V(77,25+Side*26,84)},
                   {8,8.1f,7.3f},16,Shirt,0);
            S.Tube({V(80,25+Side*25,84),V(63,25+Side*30,82),V(55,25+Side*32,82),V(35,25+Side*35,79.6)},
                   {5.5f,5.5f,5.6f,3.4f},16,Skin,0);
            Line(S,V(40,25+Side*34,80),V(36,25+Side*35,79.7),3.98f,Ivory);
            // Fingers point towards the footboard. The thumb lies inwards.
            Oval(S,V(31,25+Side*35,79),V(6,4.5,2.48),Skin,18);
            for (int32 I=0; I<4; ++I)
            {
                const float Y = 25+Side*(32.3f+1.8f*I);
                const float L = 7.3f-1.23f*FMath::Abs(I-1);
                const V Base(27,Y,79), Joint(27-L*.54,Y+.22*Side,78.5), Tip(27-L,Y+.49*Side,77.46);
                S.Tube({Base,Joint,Tip},{1.03f,.91f,.74f},9,Skin,0);
                Oval(S,Tip,V(.8,.76,.77),Skin,10);
                Oval(S,Tip+V(.18,0,.65),V(.69,.48,.16),C(.84f,.6f,.5f),8);
            }
            Line(S,V(33,25+Side*32,79),V(28,25+Side*28,77.8),1.22f,Skin);
            Oval(S,V(28,25+Side*28,77.8),V(1.19,1.14,1.21),Skin);
            Line(S,V(102,25+Side*10,94.7),V(93,25,97.5),.63f,Trim);
        }
        for (int32 I=0; I<35; ++I)
        {
            const float X = 44+.31f*I;
            const float Y = -9.2f+.33f*(I%5)+.15f*(X-44);
            const float Z = 83.8f+.2f*(X-44);
            Line(S,V(X,Y,Z),V(X+1,Y+.24,Z+.13),.037f,Hair*2);
        }
        const auto Cloth = [](float U,float W)
        {
            const float X = -54+121*U;
            const float Y = W*94-47, D = FMath::Abs(Y);
            const float Body = (13+8*Ease(X,1,62))*Bell(Y,22);
            const float Feet = 18*Bell(D-10,6)*Bell(X+38,10);
            const float Hem = Ease(D,39,47);
            const float Ripple = (1.5f*FMath::Sin(.31f*X+.32f*Y)+.6f*FMath::Sin(.72f*X-.27f*Y))*(1-Hem);
            return V(X,25+Y,78+Body+Feet+Ripple-15*Hem);
        };
        Surface(S,48,44,Sheet,Cloth,false);
        Surface(S,44,5,Sheet*.92f,[&](float U,float W)
        {
            const V Edge = Cloth(0,U);
            return FMath::Lerp(Edge,V(-61,Edge.Y,62+2*FMath::Cos(14*U)),W);
        },false);
        Surface(S,12,44,Ivory,[&](float U,float W)
        {
            return Cloth(.87f+.13f*U,W)+V(0,0,.45+1.5*FMath::Sin(U*UE_PI));
        },false);
        for (int32 I=0; I<42; ++I) Line(S,Cloth(.87f,I/42.f)+V(0,0,.6),Cloth(.87f,(I+1)/42.f)+V(0,0,.6),.32f,Trim);
        return S;
    }

    enum Piece : int32
    {
        PatientBody, PatientHead, Page, Cart, Case, Lid, Halo, Cable, FirstDoctor,
        Body=0, Head, FirstLimb, LimbCount=6, PersonCount=FirstLimb+2*LimbCount
    };

    FShape Uniform(bool bVale,C Flesh)
    {
        FShape S;
        const C Coat = bVale? Ivory : Sea;
        Oval(S,V(0,0,0),V(12,16,12),Ink);
        Line(S,V(0,0,53),V(1,0,69),6.5f,Flesh);
        Surface(S,26,18,Coat,[bVale](float U,float W)
        {
            const float A = UE_TWO_PI*U;
            const float T = bVale? -21+78*W : -9+66*W;
            const float Shoulders = Ease(T,19,46), Collar=Ease(T,48,57);
            const float Width = 15+4*Shoulders-11*Collar+3*Ease(-T,0,17);
            const float Depth = 11+2*Shoulders-6*Collar+1.4f*Bell(T,7);
            return V(FMath::Cos(A)*(Depth+.32f*FMath::Sin(A*12+.07f*T)),FMath::Sin(A)*Width,T);
        });
        for (const float Side : {-1.f,1.f})
        {
            Line(S,V(5,8*Side,56),V(13.5,0,37),1.25f,bVale? Sea:Trim);
            Oval(S,V(0,Side*17,46),V(7.8,6.6,7.6),Coat);
        }
        Slab(S,V(12.4,-8,33),V(.8,4.4,5.4),Ivory);
        Slab(S,V(13.3,-8,37),V(.25,4.4,1.5),bVale? Sea:Ink);
        Slab(S,V(13.3,-9.7,32),V(.25,1.35,2),Silver);
        for (int32 I=0; I<3; ++I) Slab(S,V(13.3,-6,31+I),V(.25,1.52,.13),Ink);
        if (bVale)
        {
            for (int32 I=0; I<5; ++I)
                Oval(S,V(12.9,-1,-11+I*11),V(.58,.55,.55),Silver,8);
            Line(S,V(11.2,10,18),V(12.2,10,29),.5f,Ink);
            Slab(S,V(12,8,15),V(.42,5.4,6),Ivory*.87f);
        }
        return S;
    }

    // Staff tracks are measured in centimetres. Plant each foot at fixed
    // distances along the path and bend the knee between the hip and ankle.
    struct Route
    {
        TArray<V> Points;
        float Length=0;
        Route(TArray<V> In) : Points(MoveTemp(In))
        {
            for (int32 I=1; I<Points.Num(); ++I) Length+=V::Dist(Points[I-1],Points[I]);
        }
        V At(float Distance) const
        {
            if (Distance<=0) return Points[0];
            for (int32 I=1; I<Points.Num(); ++I)
            {
                const V Span=Points[I]-Points[I-1];
                if (Distance<=Span.Size()) return Points[I-1]+Span.GetSafeNormal()*Distance;
                Distance-=Span.Size();
            }
            return Points.Last();
        }
        float Heading(float D) const { return (At(D+27)-At(D-27)).Rotation().Yaw; }
    };

    V Joint(V Base,V Tip,V Guide,float HalfLength)
    {
        const V Mid=(Base+Tip)*.5, Dir=(Tip-Base).GetSafeNormal();
        const V Bend=(Guide-Dir*(Dir|Guide)).GetSafeNormal();
        return Mid+Bend*FMath::Sqrt(FMath::Max(0.,HalfLength*HalfLength-V::DistSquared(Base,Mid)));
    }
}

AHospitalPeople::AHospitalPeople()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Cast")));
    PrimaryActorTick.bCanEverTick=false;
}

void AHospitalPeople::BeginPlay()
{
    Super::BeginPlay();
    using namespace BedsideCast;
    UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Verdant/M_Ground.M_Ground"));
    const auto Add = [&](const FShape& Shape)
    {
        UStaticMeshComponent* Part=NewObject<UStaticMeshComponent>(this);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(Shape.Build(this));
        Part->SetMaterial(0,Mat);
        Part->RegisterComponent();
        Pieces.Add(Part);
        return Part;
    };
    Add(Patient());
    Add(Face(true,false,Skin))->SetRelativeLocationAndRotation(V(128,25,96),FRotator(87,180,-10));

    FShape Paper, Trolley, Box, Cover, Band, Wire;
    Slab(Paper,V(0,0,.13),V(13,9,.12),Ivory);
    for (int32 I=0; I<9; ++I)
        Slab(Paper,V(-9+I*1.63,0,.26),V(.11,I%3==0?4.2:6.8,.03),Silver);
    Line(Paper,V(0,-9,.3),V(0,9,.3),.12f,Ivory);
    for (int32 I=0; I<18; ++I)
        Line(Paper,V(8+FMath::Sin(I*1.3),-4+.47*I,.28),V(8+FMath::Sin((I+1)*1.3),-4+.47*(I+1),.28),.09f,Ink);
    Add(Paper);
    Slab(Trolley,V(0,0,88),V(24,19,2),Silver);
    Line(Trolley,V(0,0,7),V(0,0,87),3.5f,Silver);
    for (int32 X : {-1,1}) for (int32 Y : {-1,1})
    {
        const V Hub(19*X,14*Y,4);
        Line(Trolley,V(0,0,7),Hub,2,Silver);
        Oval(Trolley,Hub,V(4,2,4),Ink,10);
    }
    Add(Trolley)->SetRelativeLocation(V(75,111,0));
    Slab(Box,V(0,0,6),V(21,16,6),Ink);
    Slab(Box,V(0,0,12),V(21,16,.65),Silver);
    Slab(Box,V(0,0,12.7),V(20,15,.35),Hair);
    Slab(Cover,V(0,-16,1.8),V(21,16,1.8),Ink);
    Slab(Cover,V(0,-16,-.18),V(18,13,.25),Trim);
    for (int32 Side : {-1,1})
    {
        Slab(Box,V(14*Side,-16,10),V(2.3,.6,2.6),Silver);
        Oval(Band,V(0,Side*10,0),V(4.4,2.1,4.4),Ink);
        Oval(Band,V(0,Side*11,0),V(3.2,1.8,3.2),Silver);
    }
    for (int32 I=0; I<28; ++I)
    {
        const auto Arc=[](int32 K){return V(0,10.5*FMath::Cos(UE_PI*K/28),15*FMath::Sin(UE_PI*K/28));};
        Line(Band,Arc(I),Arc(I+1),1.22f,Silver);
        Line(Band,Arc(I)+V(3.6,0,0),Arc(I+1)+V(3.6,0,0),.41f,Silver);
    }
    Wire.Tube({V(130,36,97),V(149,51,89),V(139,75,89),V(116,94,67),V(96,107,97)},
              {.55f,.55f,.55f,.55f,.55f},8,Ink,0);
    Add(Box); Add(Cover); Add(Band); Add(Wire);
    for (bool bVale : {true,false})
    {
        const C Flesh=bVale? C(.57f,.3f,.18f): C(.39f,.19f,.115f);
        Add(Uniform(bVale,Flesh));
        Add(Face(false,bVale,Flesh));
        for (int32 Side : {-1,1})
        {
            const auto Segment=[&](float A,float B,C Shade)
            {
                FShape S;
                S.Tube({V(0,0,0),V(0,0,-14),V(0,0,-30)},{A,A*.5f+B*.58f,B},12,Shade,0);
                Oval(S,V(0,0,-30),V(B,B,B*.65),Shade,10);
                Add(S);
            };
            Segment(9,7,Ink); Segment(7.3f,6.5f,Ink);
            FShape Shoe, Palm;
            Oval(Shoe,V(4,0,-2.5),V(13,5.5,5.5),Ink*2);
            Slab(Shoe,V(4,0,-6.7),V(11,5,1.2),Silver);
            Add(Shoe);
            Segment(7.3f,6,bVale? Ivory:Sea);
            Segment(5.8f,4.3f,bVale? Ivory:Sea);
            Oval(Palm,V(0,0,-3),V(4.1,2.7,5.9),Flesh);
            for (int32 I=0; I<4; ++I)
                Line(Palm,V(1.8*I-2.7,0,-6),V(1.8*I-2.7,-Side,-12+FMath::Abs(I-1)),.96f,Flesh);
            Line(Palm,V(3.5,0,-2),V(5,-Side*2,-7),1.32f,Flesh);
            Add(Palm);
        }
    }
    Present(0);
}

void AHospitalPeople::Present(float Fraction)
{
    using namespace BedsideCast;
    if (Pieces.Num()!=FirstDoctor+2*PersonCount) return;
    const float T=FMath::Clamp(Fraction,0.f,1.f);
    const auto Set=[&](int32 K,V P,FRotator R=FRotator::ZeroRotator)
    {
        Pieces[K]->SetRelativeLocationAndRotation(P,R);
    };
    const auto Limb=[&](int32 K,V A,V B)
    {
        Pieces[K]->SetRelativeLocationAndRotation(A,FQuat::FindBetweenNormals(-V::UpVector,(B-A).GetSafeNormal()));
        Pieces[K]->SetRelativeScale3D(V(1,1,V::Dist(A,B)/30));
    };
    static const Route NearRoute({V(-472,-157,0),V(-334,-157,0),V(-146,-92,0),V(-92,-60,0),V(176,-60,0)});
    static const Route FarRoute({V(-491,-106,0),V(-339,-106,0),V(-197,-80,0),V(-151,-35,0),
                                 V(-151,113,0),V(-110,158,0),V(75,158,0),V(131,158,0),V(131,109,0)});
    const float PutPage=Ease(T,.465f,.499f), ReleasePage=Ease(T,.52f,.56f);
    const float PutCase=Ease(T,.455f,.478f), Open=Ease(T,.628f,.657f);
    const float PickUp=Ease(T,.657f,.682f), Fit=Ease(T,.682f,.758f);
    const V Frame=FMath::Lerp(V(81,111,104+22*PickUp),V(130,25,97),Fit)
                + V(0,0,14*FMath::Sin(Fit*UE_PI));
    Set(Halo,Frame,FRotator(90*(1-PickUp),0,0));
    Pieces[Halo]->SetVisibility(Open>.54f);
    Pieces[Cable]->SetVisibility(Fit>=1);
    for (int32 Who=0; Who<2; ++Who)
    {
        const bool bVale=Who==0;
        const int32 First=FirstDoctor+Who*PersonCount;
        const Route& Path=bVale? NearRoute : FarRoute;
        const float Pause=bVale? Path.Length*.57f : Path.Length-105;
        const bool bFirstLeg=bVale? T<.383f : T<.666f;
        const float Start=bFirstLeg? 0 : Pause;
        const float Span=bFirstLeg? Pause : Path.Length-Pause;
        const float Progress=bVale? (bFirstLeg? Ease(T,.19f,.324f): Ease(T,.383f,.461f))
                                  : (bFirstLeg? Ease(T,.21f,.439f): Ease(T,.666f,.737f));
        const float Distance=Start+Progress*Span;
        const float Turn=bVale? Ease(T,.448f,.465f) : Ease(T,.425f,.448f);
        const float Yaw=FMath::Lerp(Path.Heading(Distance),-90.f,Turn)-
                        (bVale? 149*Ease(T,.548f,.606f) : 0);
        const FRotator R(0,Yaw,0);
        const V Ahead=R.Vector(), Right=R.RotateVector(V::RightVector);
        const int32 Steps=FMath::CeilToInt(Span/46);
        const float Phase=Progress*(Steps+1);
        const float Swing=FMath::Sin(Phase*UE_PI);
        const V Hip=Path.At(Distance)+V(0,0,87-1.6f*Swing*Swing);
        const float Lean=bVale? PutPage*(1-ReleasePage): Ease(T,.712f,.747f)*(1-Ease(T,.769f,.798f));
        const FRotator Torso(-26*Lean,Yaw,0);
        Set(First+Body,Hip,Torso);
        const float Glance=bVale? 52*Ease(T,.305f,.33f)*(1-Ease(T,.36f,.39f)):0;
        Set(First+Head,Hip+Torso.RotateVector(V(1,0,69)),FRotator(-7-22*Turn+2*FMath::Sin(92*T),Yaw+Glance,0));
        const V Document=FMath::Lerp(Hip+Ahead*32+V(0,0,27),V(175,-117,80),PutPage);
        const V Kit=FMath::Lerp(Hip+Ahead*35+V(0,0,8),V(75,111,90),PutCase);
        if (bVale) Set(Page,Document,FRotator(27*(1-PutPage),Yaw*(1-PutPage),0));
        else
        {
            const FRotator KitRotation(0,Yaw+90,0);
            Set(Case,Kit,KitRotation);
            Set(Lid,Kit+KitRotation.RotateVector(V(0,16,13)),FRotator(0,Yaw+90,101*Open));
        }
        for (int32 Index=0; Index<2; ++Index)
        {
            const float Side=2*Index-1;
            const int32 Base=First+FirstLimb+Index*LimbCount;
            // Each shoe rests on a planted point while the opposite leg swings.
            const float Step=2*FMath::FloorToFloat((Phase-Index)/2)+Index;
            const float From=Start+Span*FMath::Clamp((Step-1)/Steps,0.f,1.f);
            const float To=Start+Span*FMath::Clamp((Step+1)/Steps,0.f,1.f);
            const float Lift=FMath::Clamp(Phase-Step,0.f,1.f);
            const float Travel=FMath::Lerp(From,To,Ease(Lift,0,1));
            const FRotator ShoeYaw(0,FMath::Lerp(Path.Heading(Travel),Yaw,Turn),0);
            const V Ankle=Path.At(Travel)+ShoeYaw.RotateVector(V(0,Side*10,8+8*FMath::Sin(UE_PI*Lift)));
            const V HipJoint=Hip+Right*Side*9;
            const V Knee=Joint(HipJoint,Ankle,Ahead,45);
            Limb(Base,HipJoint,Knee);
            Limb(Base+1,Knee,Ankle);
            Set(Base+2,Ankle,ShoeYaw);
            const V Shoulder=Hip+Torso.RotateVector(V(0,Side*18,46));
            const V Rest=Hip+Right*Side*23+Ahead*(7+Side*10*Swing)+V(0,0,-9);
            V Wrist;
            if (bVale)
                Wrist=FMath::Lerp(Document+Right*Side*10+V(0,0,5),Rest,ReleasePage);
            else
            {
                const V Grip=Kit+Right*Side*22+V(0,0,10);
                const V Handle=Kit+V(Side*14,-12+27*Open,17+19*FMath::Sin(UE_PI*Open));
                const V Reach=FMath::Lerp(Grip,Handle,Ease(T,.612f,.637f));
                const V Hold=FMath::Lerp(Reach,Frame+V(Side*9,7,5),Ease(T,.65f,.666f));
                Wrist=FMath::Lerp(Hold,Rest,Ease(T,.761f,.792f));
            }
            const V Elbow=Joint(Shoulder,Wrist,Right*Side-Ahead*.6-V::UpVector,31);
            Limb(Base+3,Shoulder,Elbow);
            Limb(Base+4,Elbow,Wrist);
            Set(Base+5,Wrist,R);
        }
    }
}
