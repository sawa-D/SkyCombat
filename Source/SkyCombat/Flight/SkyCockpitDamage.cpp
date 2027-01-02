#include "SkyCockpitDamage.h"

namespace
{
    constexpr float InstrumentFlicker = 1.4f;
    constexpr float MessageTime = 3.f;

    void ToPanel(const FVector& Direction, int32& Column, int32& Row)
    {
        const FRotator Angle = Direction.Rotation();
        // -4 and 4 are the same monitor, straight behind.
        Column = FMath::RoundToInt(Angle.Yaw / FSkyCockpitDamage::ColumnDegrees);
        Column = Column <= -4 ? 4 : Column;
        Row = FMath::RoundToInt(Angle.Pitch / FSkyCockpitDamage::RowDegrees);
    }

    /** The neighbour one step closer to the nose. */
    void StepToFront(int32& Column, int32& Row)
    {
        if (Column != 0)
        {
            Column -= FMath::Sign(Column);
        }
        else
        {
            Row -= FMath::Sign(Row);
        }
    }

    bool IsFront(int32 Column, int32 Row)
    {
        return Column == 0 && Row == 0;
    }
}

void FSkyCockpitDamage::Reset()
{
    *this = FSkyCockpitDamage();
}

int32 FSkyCockpitDamage::GetWorkingMonitors() const
{
    int32 Dark = 0;
    for (const FSkyMonitor& Monitor : Monitors)
    {
        Dark += Monitor.bFails ? 1 : 0;
    }
    return AllMonitors - Dark;
}

void FSkyCockpitDamage::Tick(float DeltaTime)
{
    for (FSkyMonitor& Monitor : Monitors)
    {
        Monitor.Age += DeltaTime;
    }
    for (float& Age : BrokenAge)
    {
        Age += Age >= 0.f ? DeltaTime : 0.f;
    }
    MessageAge += DeltaTime;
}

void FSkyCockpitDamage::Strike(const FVector& From, int32 Count)
{
    for (int32 Index = 0; Index < Count; ++Index)
    {
        // Monitors are the heart of it; every second break takes a display instead.
        if (Breaks++ % 2 == 0)
        {
            BreakMonitor(From);
        }
        else
        {
            BreakInstrument();
        }
    }
}

FSkyMonitor* FSkyCockpitDamage::Find(int32 Column, int32 Row)
{
    return Monitors.FindByPredicate([=](const FSkyMonitor& Monitor) { return Monitor.Column == Column && Monitor.Row == Row; });
}

void FSkyCockpitDamage::BreakMonitor(const FVector& From)
{
    int32 Column, Row;
    ToPanel(From, Column, Row);
    // Where it is already dark, the damage spreads toward the nose.
    for (const FSkyMonitor* Hit = Find(Column, Row); Hit && Hit->bFails; Hit = Find(Column, Row))
    {
        StepToFront(Column, Row);
    }
    if (IsFront(Column, Row) && Find(0, 0))
    {
        // The front one never goes dark; one beside it does.
        const int32 Side = FMath::RandBool() ? 1 : -1;
        for (const int32 Next : { Side, -Side, Side * 2, -Side * 2 })
        {
            const FSkyMonitor* Beside = Find(Next, 0);
            if (!Beside || !Beside->bFails)
            {
                Column = Next;
                break;
            }
        }
    }

    auto Disturb = [this](int32 AtColumn, int32 AtRow, bool bFails)
    {
        FSkyMonitor* Monitor = Find(AtColumn, AtRow);
        if (!Monitor && Monitors.Num() < MaxMonitors)
        {
            Monitor = &Monitors.AddDefaulted_GetRef();
            Monitor->Column = AtColumn;
            Monitor->Row = AtRow;
        }
        if (Monitor && bFails && !Monitor->bFails)
        {
            Monitor->bFails = true;
            Monitor->Age = 0.f;
        }
    };
    const bool bFront = IsFront(Column, Row);
    Disturb(Column, Row, !bFront);
    Message = bFront ? TEXT("FRONT MONITOR DAMAGED") : TEXT("MONITOR LOST");
    MessageAge = 0.f;
    if (!bFront)
    {
        StepToFront(Column, Row);
        Disturb(Column, Row, false);
    }
}

void FSkyCockpitDamage::BreakInstrument()
{
    TArray<int32, TInlineAllocator<4>> Working;
    for (int32 Index = 0; Index < int32(ESkyInstrument::Count); ++Index)
    {
        if (BrokenAge[Index] < 0.f)
        {
            Working.Add(Index);
        }
    }
    if (Working.IsEmpty())
    {
        return;
    }
    const int32 Chosen = Working[FMath::RandHelper(Working.Num())];
    BrokenAge[Chosen] = 0.f;
    static const TCHAR* Names[] = { TEXT("RADAR LOST"), TEXT("SIGHT LOST"), TEXT("WARNING SYSTEM LOST"), TEXT("HORIZON LOST") };
    Message = Names[Chosen];
    MessageAge = 0.f;
}

bool FSkyCockpitDamage::Shows(ESkyInstrument Instrument) const
{
    const float Age = BrokenAge[int32(Instrument)];
    if (Age < 0.f)
    {
        return true;
    }
    // Off for longer and longer.
    return Age < InstrumentFlicker && FMath::Frac(Age * 7.3f + FMath::Sin(Age * 31.f) * 0.3f) > 0.25f + 0.65f * Age / InstrumentFlicker;
}

bool FSkyCockpitDamage::IsDark(const FVector& Direction) const
{
    int32 Column, Row;
    ToPanel(Direction, Column, Row);
    const FSkyMonitor* Monitor = Find(Column, Row);
    return Monitor && GetMonitorState(*Monitor) > 1.5f;
}

float FSkyCockpitDamage::GetMonitorState(const FSkyMonitor& Monitor) const
{
    if (!Monitor.bFails)
    {
        // Lasting trouble; mild in front, so that the game stays playable.
        return IsFront(Monitor.Column, Monitor.Row) ? 0.28f : 0.6f;
    }
    return 1.f + FMath::Clamp((Monitor.Age - FailDelay) / 0.35f, 0.f, 1.f);
}

FString FSkyCockpitDamage::GetMessage() const
{
    return MessageAge < MessageTime ? Message : FString();
}

FString FSkyCockpitDamage::GetReport() const
{
    FString Text = FString::Printf(TEXT("breaks=%d broken="), Breaks);
    for (int32 Index = 0; Index < int32(ESkyInstrument::Count); ++Index)
    {
        Text += BrokenAge[Index] >= 0.f ? TEXT("RSWH")[Index] : TEXT('-');
    }
    for (const FSkyMonitor& Monitor : Monitors)
    {
        Text += FString::Printf(TEXT(" (%d,%d)%.1f"), Monitor.Column, Monitor.Row, GetMonitorState(Monitor));
    }
    return Text;
}
