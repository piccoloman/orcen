#include "OrcenStairs.h"
#include "OrcenArena.h"

namespace OrcenStairs
{
    void FFlight::Finish(FVector Entry, FVector Exit)
    {
        const FVector Lift(0,0,OrcenGallery::GalleryStandOffset);
        Foot = Entry + Lift;
        Top = Exit + Lift;
        Path.Add(Foot);
        Lengths.Add(0.);
        auto Add = [&](FVector P)
        {
            const double Length = Lengths.Last() + FVector::Dist(P, Path.Last());
            Path.Add(P);
            Lengths.Add(Length);
        };
        for (const FStep& Step : Steps)
        {
            Bounds += Step.Start;
            Bounds += Step.End;
            Add((Step.Start + Step.End)*.5 + Lift);
        }
        Bounds = Bounds.ExpandBy(Width*.5);
        Add(Top);
    }

    const TArray<FFlight>& Flights()
    {
        using namespace OrcenGallery;
        static const TArray<FFlight> Built = []()
        {
            TArray<FFlight> Result;
            const int32 Count = FMath::RoundToInt(DeckZ/Riser);
            FFlight& Spiral = Result.AddDefaulted_GetRef();
            Spiral.Id = 3;
            Spiral.Width = 184.;
            Spiral.Center = FVector(1390,1115,0);
            Spiral.bSpiral = true;
            auto Rim = [&](double U)
            {
                const double Angle = FMath::DegreesToRadians(135. + 225.*U);
                return Spiral.Center + FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*178.;
            };
            for (int32 I=0; I<Count; ++I)
            {
                const FVector Rise(0,0,(I+1)*DeckZ/Count);
                Spiral.Steps.Add({Rim(double(I)/Count)+Rise,Rim(double(I+1)/Count)+Rise,false});
            }
            const FVector Mouth(Rim(1.).X,InnerY,DeckZ);
            Spiral.Steps.Add({Spiral.Steps.Last().End,Mouth,true});
            Spiral.Finish(Rim(0.) + FVector(1,1,0).GetSafeNormal()*StairLanding,
                Mouth + FVector(0,StairLanding,0));

            FFlight& Turn = Result.AddDefaulted_GetRef();
            Turn.Id = 4;
            Turn.bSpiral = false;
            Turn.Width = 180.;
            const int32 Split = Count/2;
            const FVector Start(1030,-825,0);
            const FVector In(1,0,0), Out(0,-1,0);
            Turn.Center = Start + In*(Split*Tread + Turn.Width*.5) + FVector(0,0,Split*DeckZ/Count);
            FVector P = Start;
            for (int32 I=0; I<Count; ++I)
            {
                if (I == Split)
                {
                    const FVector Bend = P + In*(Turn.Width*.5);
                    P = Bend + Out*(Turn.Width*.5);
                    Turn.Steps.Add({Turn.Steps.Last().End,Bend,true});
                    Turn.Steps.Add({Bend,P,true});
                }
                P.Z = (I+1)*DeckZ/Count;
                const FVector Next = P + (I<Split ? In : Out)*Tread;
                Turn.Steps.Add({P,Next,false});
                P = Next;
            }
            const FVector End(P.X,-InnerY,DeckZ);
            Turn.Steps.Add({P,End,true});
            Turn.Finish(Start-In*StairLanding,End+Out*StairLanding);
            return Result;
        }();
        return Built;
    }

    const FFlight* Find(int32 Id)
    {
        return Flights().FindByPredicate([Id](const FFlight& F){ return F.Id==Id; });
    }

    double FFlight::Height(FVector P) const
    {
        if (!Bounds.IsInsideOrOnXY(P) || FMath::Abs(P.Y)>=OrcenGallery::InnerY) return 0.;
        // The square turn carries the whole landing, including its outer corner.
        const double Half = Width*.5;
        if (!bSpiral && FMath::Abs(P.X-Center.X)<=Half && FMath::Abs(P.Y-Center.Y)<=Half)
            return Center.Z;
        if (bSpiral)
        {
            const FVector D = P-Center;
            const double R = D.Size2D();
            const FStep& Bridge = Steps.Last();
            if (P.Y >= Bridge.Start.Y && FMath::Abs(P.X-Bridge.Start.X)<=Half) return Bridge.Start.Z;
            if (FMath::Abs(R-FVector::Dist2D(Center,Bridge.Start))>Half) return 0.;
            const double Start = FRotator::ClampAxis((Steps[0].Start-Center).Rotation().Yaw);
            const double A = FRotator::ClampAxis(D.Rotation().Yaw);
            if (A<Start) return 0.;
            return Steps[FMath::Min(Steps.Num()-2,int32((A-Start)/(360.-Start)*(Steps.Num()-1)))].Start.Z;
        }
        for (const FStep& Step : Steps)
        {
            const FVector Delta = Step.End-Step.Start;
            const FVector Dir = Delta.GetSafeNormal2D();
            const double U = (P-Step.Start).Dot(Dir);
            if (U>=0. && U<=Delta.Size2D() && FVector::Dist2D(P,Step.Start+Dir*U)<=Half) return Step.Start.Z;
        }
        return 0.;
    }

    const FFlight* At(FVector Point)
    {
        return Flights().FindByPredicate([&](const FFlight& F){ return F.Height(Point)>0.; });
    }

    double FFlight::Progress(FVector P) const
    {
        double Nearest = DBL_MAX, Along = 0.;
        for (int32 I=1; I<Path.Num(); ++I)
        {
            const FVector A = Path[I-1], D = Path[I]-A;
            const double U = FMath::Clamp(FVector::DotProduct(P-A,D.GetSafeNormal2D())/D.Size2D(),0.,1.);
            const double Error = FVector::DistSquared2D(P,A+D*U);
            if (Error >= Nearest) continue;
            Nearest = Error;
            Along = FMath::Lerp(Lengths[I-1],Lengths[I],U);
        }
        return Along;
    }

    FVector FFlight::Point(double Along) const
    {
        for (int32 I=1; I<Path.Num(); ++I)
            if (Along <= Lengths[I]) return FMath::Lerp(Path[I-1],Path[I],
                FMath::Max(0.,(Along-Lengths[I-1])/(Lengths[I]-Lengths[I-1])));
        return Top;
    }

    FVector FFlight::Ahead(FVector From, FVector To, double Distance) const
    {
        const double A = Progress(From), B = Progress(To);
        if (FMath::Abs(B-A)<=Distance) return To;
        return Point(A+FMath::Sign(B-A)*Distance);
    }

    double FFlight::Seconds(FVector From, FVector To, double Speed) const
    {
        if (!(Speed>0.)) return DBL_MAX;
        const double Run = FMath::Abs(Progress(To)-Progress(From));
        return FMath::Max(Run,FVector::Dist(From,To))/FMath::Min(Speed,double(OrcenGallery::StairSpeedLimit));
    }

    double FFlight::MoveSpeed(FVector From, FVector Toward, double Speed) const
    {
        const double D = FMath::Abs(Progress(Toward)-Progress(From));
        const double Horizontal = FVector::Dist2D(From,Toward);
        const double Limit = FMath::Min(Speed,double(OrcenGallery::StairSpeedLimit));
        return D>Horizontal ? Limit*Horizontal/D : Limit;
    }
}
