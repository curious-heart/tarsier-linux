#include "dr_parameters.h"
#include "dr_registers.h"

const float DrParameters::seconds[] = {
    0.50f, 0.55f, 0.60f, 0.65f, 0.70f, 0.75f, 0.80f, 0.85f, 0.90f,
    0.95f, 1.00f, 1.05f, 1.10f, 1.15f, 1.20f, 1.25f, 1.30f
};

static quint16 durationMs(int index)
{
    return quint16(qRound(DrParameters::seconds[index] * 1000));
}

int DrParameters::monitoringIndex(quint16 milliseconds)
{
    const int rounded = ((milliseconds + 5) / 10) * 10;
    for (int i = 0; i < MAX_EXPOSURE_DURA_STEP; ++i)
        if (durationMs(i) == rounded)
            return i;
    return -1;
}

QMap<int, quint16> DrParameters::registerValues() const
{
    if (!valid())
        return {};
    return {{VoltSet, quint16(voltage)}, {FilamentSet, quint16(current)},
            {ExposureTime, durationMs(durationIndex)}};
}

bool DrParameters::matchesRecovery(const QMap<int, quint16> &values) const
{
    return !values.isEmpty() && values == registerValues();
}
