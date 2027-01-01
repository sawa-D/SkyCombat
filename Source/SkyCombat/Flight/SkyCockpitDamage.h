// What is broken in the cockpit. Every hit breaks one thing: a monitor in the direction it came from, or a display.

#pragma once

#include "CoreMinimal.h"

enum class ESkyInstrument : uint8
{
    /** Enemy and clouds on the round display. */
    Radar,
    /** Reticle, target box, aim ring, speed and altitude. */
    Sight,
    /** Missile and lock warnings, on screen and by sound. */
    Warning,
    Horizon,
    Count
};

/** One monitor. Columns are 45 degrees wide counted to the right from the nose, rows 40 degrees high counted up. */
struct FSkyMonitor
{
    int32 Column = 0;
    int32 Row = 0;
    /** Goes dark shortly after being hit; otherwise the picture only stays disturbed. */
    bool bFails = false;
    float Age = 0.f;
};

class SKYCOMBAT_API FSkyCockpitDamage
{
public:
    /** Most monitors that can be damaged at once; M_Monitors has this many parameters, Panel0 and up. */
    static constexpr int32 MaxMonitors = 8;
    static constexpr float ColumnDegrees = 45.f;
    static constexpr float RowDegrees = 40.f;
    /** Seconds from the hit until the monitor is dark. */
    static constexpr float FailDelay = 1.3f;

    void Reset();
    void Tick(float DeltaTime);

    /** Breaks things, one by one. From points at the shooter, in the aircraft's own axes. */
    void Strike(const FVector& From, int32 Breaks);

    bool IsWorking(ESkyInstrument Instrument) const { return BrokenAge[int32(Instrument)] < 0.f; }
    /** Whether to draw a display now: a broken one flickers before it stays off. */
    bool Shows(ESkyInstrument Instrument) const;
    /** Whether the monitor in this direction (aircraft axes) is dark. */
    bool IsDark(const FVector& Direction) const;

    const TArray<FSkyMonitor>& GetMonitors() const { return Monitors; }
    /** For the material: 0-1 how disturbed the picture is, 1-2 how dark it has become. */
    float GetMonitorState(const FSkyMonitor& Monitor) const;

    /** Monitors all around the pilot, from straight down to straight up. */
    static constexpr int32 AllMonitors = 8 * 5;
    /** How many still show a picture, even a disturbed one. */
    int32 GetWorkingMonitors() const;

    int32 GetBreaks() const { return Breaks; }
    /** What broke last, shown for a while. Empty when there is nothing to say. */
    FString GetMessage() const;
    FString GetReport() const;

private:
    void BreakMonitor(const FVector& From);
    void BreakInstrument();
    FSkyMonitor* Find(int32 Column, int32 Row);
    const FSkyMonitor* Find(int32 Column, int32 Row) const { return const_cast<FSkyCockpitDamage*>(this)->Find(Column, Row); }

    TArray<FSkyMonitor> Monitors;
    float BrokenAge[int32(ESkyInstrument::Count)] = { -1.f, -1.f, -1.f, -1.f };
    int32 Breaks = 0;
    FString Message;
    float MessageAge = 0.f;
};
