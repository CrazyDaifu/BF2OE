#pragma once

namespace JetP1FuelPolicy {
static unsigned int rechargeStep(unsigned int rawDt) {
    return rawDt <= 100u ? rawDt : 100u;
}

static bool delayElapsed(unsigned int now, unsigned int exhaustedAt,
                         unsigned int delayMs) {
    return now - exhaustedAt >= delayMs;
}

static unsigned int fuelAfterExhaustion(unsigned int capacity,
                                        unsigned int rechargeMs,
                                        unsigned int elapsedMs) {
    if (elapsedMs >= rechargeMs) return capacity;
    return (capacity * elapsedMs) / rechargeMs;
}
}
