#pragma once

#include "ir/Patch.h"
#include <vector>

namespace autosynth
{

// Port of autosynth/fit/partialfit.py -- the recommended fitter.
//
//   audio
//     -> track sinusoidal partials
//     -> group them into harmonic sources (greedy multi-f0)
//     -> one oscillator per source, tuned to that source's own fundamental
//     -> estimate the filter from the dominant source, split into base + env
//     -> solve levels by non-negative least squares
//
// The ordering is the substance. Estimating and removing the filter *before*
// reading waveforms is what stops a saw behind a closed filter being read as a
// triangle; anchoring the cutoff to a joint waveform/cutoff search is what
// makes its absolute value identifiable at all.
class PartialFit
{
public:
    // Most noise a *pitched* patch may carry. Our noise source is flat and
    // static, so it stands in badly for the shaped, note-correlated content a
    // real recording has; left unbounded the level solve and then refinement
    // drove a violin to 41% noise and the patch hissed. Unpitched material
    // takes a different branch and is not bounded by this.
    static constexpr float kMaxPitchedNoise = 0.12f;

    // The share of tracked energy that has to be non-harmonic before the full
    // ceiling above is allowed. Below it the ceiling scales down in proportion.
    //
    // A ceiling fixed in advance says "every pitched sound may hiss this much",
    // which is wrong in the one direction that matters: the level solve takes
    // whatever it is offered, because broadband energy lowers a log-spectral
    // error wherever the harmonic fit is imperfect. Measured between the
    // harmonics, a violin reads 0.29 and a clarinet 0.06, so the violin gets
    // the full ceiling and the clarinet a fifth of it.
    static constexpr double kFullNoiseShare = 0.35;

    struct Options
    {
        Options() : noteHz(0.0), gateSeconds(-1.0), hop(256),
        maxOscillators(kNumOsc), tolCents(50.0) {}
        double noteHz;      // 0 means "use the detected f0"
        double gateSeconds; // negative means "detect it"
        int hop;
        int maxOscillators;
        double tolCents;

        // Both level calibrations render, so fitting needs a synth as much as
        // refinement does. Without one they are skipped and the levels stay as
        // the factorisation left them, which is a scale nobody has checked.
        Renderer renderer;
    };

    static Patch fit (const float* samples, int numSamples, double sampleRate,
                      const Options& options = {});

    // Solve oscillator and noise levels against the target.
    //
    // The factorisation gives each source's shape reliably, but its scale is
    // split arbitrarily and does not map one-to-one onto `level` -- the
    // waveform tables are peak-normalised in time, not by harmonic amplitude.
    static Patch calibrateLevels (Patch patch, const float* target, int numSamples,
                                  double sampleRate, double gateSeconds,
                                  const Renderer& renderer,
                                  float noiseCeiling = kMaxPitchedNoise);

    // Sets the noise level so the *rendered* result carries as much
    // inter-harmonic energy as the target does.
    //
    // The level solve decides this today, and it decides it badly: noise is one
    // column in a least squares against everything else, so anything that
    // changes how the oscillators render changes how much noise they leave for
    // it. Fitting an attack curve -- which has nothing to do with noise --
    // dropped a violin from 0.09 to 0.015 and audibly stripped the bow off it.
    //
    // Measured and closed-loop instead: render, measure, scale, repeat. Two
    // passes are enough because the relationship is close to proportional, and
    // it is the same measurement `autosynth diff` prints as noisiness.
    static Patch calibrateNoise (Patch patch, const float* target, int numSamples,
                                 double sampleRate, double gateSeconds, float ceiling,
                                 const Renderer& renderer);

    // A second source carrying the attack transient, when one earns its slot.
    //
    // A recording's rise is not one shape. A clarinet reaches 0.45 of its peak
    // inside fifty milliseconds, settles back to 0.41 by a hundred, and only
    // then swells to full over the next third of a second -- and an ADSR attack
    // is monotonic by construction, so a fit can have the chiff or the swell
    // and not both. At the fitted attack of half a second, and with Vital
    // squaring the envelope, the level ten milliseconds in comes out at 0.02
    // against a recording's 0.23; reaching that needs a curve near 33, which no
    // preset can hold.
    //
    // So the shape needs two sources, which is what an oscillator with its own
    // envelope is for. The amplitude envelope takes the fast half and the
    // oscillators take the slow one -- it multiplies everything, so a fast
    // source behind a slow master still arrives slowly, which is why the first
    // attempt at this, bolted onto the noise source, could not have worked.
    //
    // Kept only when it earns the slot, measured on the render: the rise has to
    // be wrong by more than a floor to begin with, and the transient has to
    // close a fifth of that gap. The first attempt had no such rule and made
    // every measurement worse at once.
    static Patch addTransient (Patch patch, const float* target, int numSamples,
                               double sampleRate, double gateSeconds, int hop,
                               const Renderer& renderer);
};

} // namespace autosynth
