#pragma once

namespace VaultPresentationClock {
constexpr float landingProgress = 0.82f;
constexpr unsigned recoveryMs = 320;
constexpr unsigned cameraRecoveryMs = 160;
constexpr unsigned movementTimeoutMs = 1000;

struct Clock {
    unsigned started, sampleAt, blendMs;
    float from, target;
    bool recovering;
    unsigned motionBudgetMs = movementTimeoutMs;

    bool live(unsigned now) const {
        // A reader can observe a publication made after it took its timestamp.
        const unsigned age = now - (recovering ? sampleAt : started);
        return age >= 0x80000000u || age < (recovering ? blendMs + recoveryMs : motionBudgetMs);
    }

    float progress(unsigned now) const {
        const unsigned age = now - sampleAt;
        if (age >= 0x80000000u) return from;
        if (recovering && age >= blendMs) {
            const unsigned elapsed = age - blendMs;
            return elapsed >= recoveryMs ? 1.0f :
                landingProgress + (1.0f - landingProgress) * (float)elapsed / (float)recoveryMs;
        }
        if (age >= blendMs) return target;
        return from + (target - from) * (float)age / (float)blendMs;
    }

    float cameraProgress(unsigned now) const {
        if (!recovering) return progress(now);
        const unsigned age = now - sampleAt;
        // The head and hands finish the same committed motion sample before
        // their separate recovery timings begin.
        if (age >= 0x80000000u || age < blendMs) return progress(now);
        const unsigned elapsed = age - blendMs;
        return elapsed >= cameraRecoveryMs ? 1.0f :
            landingProgress + (1.0f - landingProgress) * (float)elapsed / (float)cameraRecoveryMs;
    }

    void commit(float accepted, unsigned now, unsigned stepMs) {
        if (recovering || !(accepted > target && accepted <= landingProgress)) return;
        from = progress(now);
        target = accepted;
        sampleAt = now;
        blendMs = stepMs;
    }

    void land(unsigned now) {
        if (recovering) return;
        const unsigned age = now - sampleAt;
        const unsigned remaining = age < blendMs ? blendMs - age : 0;
        from = progress(now);
        target = landingProgress;
        sampleAt = now;
        // Finish any outstanding authored motion before timing the return.
        blendMs = from < landingProgress ? (remaining ? remaining : 16u) : 0;
        recovering = true;
    }
};
} // namespace VaultPresentationClock
