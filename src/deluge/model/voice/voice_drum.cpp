/// @file
/// @brief SynthMode::DRUM's engine: a lightweight drum voice built for a very low CPU cost.
///
/// One tone oscillator (source 0) tuned by LOCAL_DRUM_TUNE, with an optional pitch drop that glides down *to* that
/// tune, the noise source the common path already put in @p oscBuffer on its own LOCAL_DRUM_NOISE_DECAY envelope, and
/// an optional noise "click" transient, plus a LOCAL_DRUM_TRANSIENT burst that snaps the attack of both bodies.
/// Four character stages sit on top, each running only while its param is non-zero: the snare wire's bandpass on
/// the noise (LOCAL_DRUM_NOISE_TONE), the output's soft-clip drive (LOCAL_DRUM_DRIVE), the tone body's darkening
/// one-pole (LOCAL_DRUM_BODY_TONE) and the click's noise-to-tone mix (LOCAL_DRUM_CLICK_TONE).
/// Giving the tone, the noise and the click each their own one-pole decay is what
/// lets a voice be a deep 808-style kick (low tune + fast pitch drop + click), a snare (short tone under a longer
/// noise sizzle), or a hat (almost pure noise) - without any of them sharing a single curve.
///
/// Per render block this is one @c renderOsc call (the band-limited, vectorised oscillator the other modes use) plus
/// one fused per-sample loop that decays what's in the buffer and adds the tone and click. With unison forced to 1
/// and no paired sources, that's a handful of instructions per sample - comfortably inside the budget for several
/// drum pads sounding at once.
///
/// The twelve DrumSynth params (LOCAL_DRUM_*) are only read here; see param.h and voice_drum's use below.

#include "definitions_cxx.hpp"
#include "dsp/oscillators/oscillator.h"
#include "model/voice/voice.h"
#include "processing/sound/sound.h"
#include "util/fixedpoint.h"
#include "util/functions.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

extern int32_t spareRenderingBuffer[][SSI_TX_BUFFER_NUM_SAMPLES];

namespace params = deluge::modulation::params;

namespace {

/// 2^(n/12) in q24 (2^24 = 1.0), the pitch-drop's starting ratio for @p n semitones up. Each entry is computed
/// independently, so no rounding error compounds along the table. Index is clamped to [0, 64].
constexpr int32_t kPitchDropRatioQ24[65] = {
    16777216,  17774841,  18831788,  19951585,  21137968,  22394897,  23726566,  25137421,  26632170,  28215802,
    29893600,  31671166,  33554432,  35549682,  37663576,  39903169,  42275935,  44789793,  47453133,  50274843,
    53264341,  56431603,  59787201,  63342333,  67108864,  71099365,  75327153,  79806339,  84551870,  89579586,
    94906266,  100549686, 106528681, 112863206, 119574402, 126684666, 134217728, 142198729, 150654306, 159612677,
    169103741, 179159172, 189812531, 201099372, 213057363, 225726413, 239148804, 253369332, 268435456, 284397459,
    301308612, 319225354, 338207482, 358318345, 379625062, 402198743, 426114725, 451452825, 478297607, 506738663,
    536870912, 568794918, 602617224, 638450708, 676414963,
};

/// The click is only rendered once its amplitude base reaches this. The exp curve's floor at the knob's minimum
/// leaves LOCAL_DRUM_CLICK_VOLUME at 4096 (a base of 1024), never exactly zero, so a threshold is what actually
/// guarantees a silent click at the bottom of the menu.
constexpr int32_t kClickMinAmpBase = 2048;

/// Once the click envelope has decayed below this it contributes nothing audible; stop spending multiplies on it.
constexpr int32_t kClickEnvFloor = 1024;

/// The transient burst's decay time constant in samples (~2 ms at 44.1 kHz): fast enough that the boost reads as a
/// snap on the attack and settles into the bodies' own decays, not as a louder body.
constexpr int32_t kTransientTauSamples = 88;

/// Once the transient envelope has decayed below this its boost is inaudible; drop it to zero and stop spending the
/// saturating adds on it.
constexpr int32_t kTransEnvFloor = 1024;

/// The noise and the click both start at full amplitude on the voice's first sample; a white-noise step that
/// large is heard as a digital pop layered on the hit. They ramp in over this many samples instead - fast enough
/// that the transient still reads as a crack. A power of two, so the fused loop's ramp >> 4 is exact.
constexpr int32_t kDrumOnsetSamples = 16; // ~0.36 ms at 44.1 kHz

/// The snare wire's bandpass centers: 2 * sin(pi * fc / 44.1 kHz) in q30, log-spaced from 300 Hz (index 0) to
/// 6 kHz (index 32) - the classic 808/909 snare "wire" sits around index 20-28. LOCAL_DRUM_NOISE_TONE's knob
/// position indexes this (param >> 25), so knob 50 lands on the top entry and knob 1 on 300 Hz.
constexpr int32_t kWireFcQ30[33] = {
    45891193,  50394103,  55338668,  60768146,  66730017,  73276384,  80464414,  88356826,  97022407,
    106536588, 116982057, 128449424, 141037937, 154856249, 170023228, 186668820, 204934939, 224976397,
    246961829, 271074610, 297513719, 326494494, 358249223, 393027457, 431095926, 472737887, 518251650,
    567948001, 622146078, 681167185, 745325830, 814917058, 890198924,
};

/// The wire's fixed damping, 0.4 in q30: a resonance peak of roughly Q 2.5 - enough to read as "wire" on a snare
/// or a metallic sheen on a hat, without the self-oscillation a lower damping would risk. The bandpass is stable
/// for any center in (0, 2) with damping above zero, and the table's top is 0.83.
constexpr int32_t kWireDampingQ30 = 429496730;

/// The drive curve's coefficients, q30: the sound-level saturation's fifth-order polynomial (15z - 10z^3 + 3z^5) / 8,
/// flat in value, slope and curvature at its +/-1 ceiling - the same character as the master bus's saturation, in
/// fixed point so the fused loop never leaves integer maths.
constexpr int32_t kDriveC1Q30 = 2013265920;  // 15/8
constexpr int32_t kDriveC3Q30 = -1342177280; // -10/8
constexpr int32_t kDriveC5Q30 = 402653184;   // 3/8

/// The curve's zero-slope is 15/8, so the drive's gain into it carries 8/15 (q30) to cancel: with the gain at 1x
/// the low-level slope through the whole stage is unity, and the knob only adds saturation, not loudness, until
/// signals reach the curve's ceiling.
constexpr int32_t kDriveCompQ30 = 572662475;

/// Level parity with the other synth modes: the fused loop below scales every envelope product back up by 2,
/// which puts the drum mix at exactly the scale the common path's noise pre-render and the oscillator's tone
/// already arrive at. No makeup gain, no compressor - the shared VCA and output loop then treat a DrumSynth
/// voice identically to every other mode: same knobs, same loudness.

/// A one-pole decay coefficient, q30: @p tau is the time constant in samples, so the envelope falls by (1 - 1/tau)
/// per sample. @p tau is clamped to keep the coefficient in (0, 2^30].
[[gnu::always_inline]] inline int32_t onePoleCoefficient(int32_t tau, int32_t minTau, int32_t maxTau) {
	tau = std::clamp(tau, minTau, maxTau);
	return (1 << 30) - ((1 << 30) / tau);
}

/// One sample of the drive's soft clip: the fused loop's output scale in, saturated out. @p gQ30 is the gain into
/// the curve with the 15/8 compensation folded in (q30, up to 2x at knob 50): small signals pass at the drive's
/// gain and loud ones compress into the ceiling, which the final saturating shift enforces. Every intermediate is
/// sized to stay inside int32 - the curve's output never exceeds its q30 ceiling, and the only shift that could
/// overflow is that last one, which saturates.
[[gnu::always_inline]] inline int32_t driveSample(int32_t x, int32_t gQ30) {
	int32_t z = multiply_32x32_rshift32(x >> 1, gQ30) << 2; // the curve's input, q30 (+/-2^30 = +/-1)
	z = z > (1 << 30) ? (1 << 30) : (z < -(1 << 30) ? -(1 << 30) : z);
	int32_t z2 = multiply_32x32_rshift32(z, z) << 2;
	int32_t t = kDriveC3Q30 + (multiply_32x32_rshift32(z2, kDriveC5Q30) << 2); // kC3 + z2 * kC5
	int32_t u = kDriveC1Q30 + (multiply_32x32_rshift32(z2, t) << 2);           // kC1 + z2 * t
	return lshiftAndSaturate<1>(multiply_32x32_rshift32(z, u) << 2);           // curve(z), back at the sample scale
}

} // namespace

void Voice::renderDrum(const Sound& sound, int32_t* oscBuffer, int32_t numSamples, int32_t overallPitchAdjust,
                       int32_t amplitudeStart, int32_t amplitudeIncrement, bool firstRender) {

	// --- the tone's base phase increment (source 0), with the overall and per-source pitch bends applied ---
	uint32_t baseIncrement = unisonParts[0].sources[0].phaseIncrementStoredValue;
	bool toneAudible = true;
	if (!adjustPitch(baseIncrement, overallPitchAdjust)) {
		toneAudible = false; // the note is pitched above what can be rendered
	}
	if (toneAudible && !adjustPitch(baseIncrement, paramFinalValues[params::LOCAL_OSC_A_PITCH_ADJUST])) {
		toneAudible = false;
	}

	// --- read the DrumSynth params for this block ---
	int32_t pdSemis = std::clamp(paramFinalValues[params::LOCAL_DRUM_PITCH_DROP] >> 8, (int32_t)0, (int32_t)64);
	int32_t aDrop = onePoleCoefficient(paramFinalValues[params::LOCAL_DRUM_PDROP_TIME], 64, 131088);
	int32_t aDecay = onePoleCoefficient(paramFinalValues[params::LOCAL_DRUM_DECAY], 16, 131088);
	int32_t aNoiseDecay = onePoleCoefficient(paramFinalValues[params::LOCAL_DRUM_NOISE_DECAY], 16, 131088);

	int32_t clickVol = paramFinalValues[params::LOCAL_DRUM_CLICK_VOLUME];
	int32_t clickAmpBase = (clickVol > 0) ? (std::min(clickVol, (int32_t)268435455) >> 2) : 0;
	bool clickOn = clickAmpBase >= kClickMinAmpBase;
	int32_t aClick = onePoleCoefficient(paramFinalValues[params::LOCAL_DRUM_CLICK_DECAY], 2, 4410);

	// The transient: LOCAL_DRUM_TRANSIENT arrives as a q30 boost amount (0..2^30 = 0..+100%, see
	// getFinalParameterValueExpWithDumbEnvelopeHack); clamped again here so nothing can push it past that.
	int32_t transBoost = std::clamp(paramFinalValues[params::LOCAL_DRUM_TRANSIENT], (int32_t)0, (int32_t)(1 << 30));
	int32_t aTrans = onePoleCoefficient(kTransientTauSamples, 16, 131088);

	// The four character params, all on the transient's unipolar "off at knob 0" mapping (0..2^30, see
	// getFinalParameterValueExpWithDumbEnvelopeHack). Each stage in the fused loop is gated on its param being
	// non-zero, so a sound that never touches them pays nothing for them.
	int32_t wireParam = std::clamp(paramFinalValues[params::LOCAL_DRUM_NOISE_TONE], (int32_t)0, (int32_t)(1 << 30));
	bool wireOn = wireParam != 0;
	int32_t wireFcQ30 = wireOn ? kWireFcQ30[std::min(wireParam >> 25, (int32_t)32)] : 0;

	int32_t driveParam = std::clamp(paramFinalValues[params::LOCAL_DRUM_DRIVE], (int32_t)0, (int32_t)(1 << 30));
	bool driveOn = driveParam != 0;
	// The gain into the curve: 1x just above knob 0, up to 2x at knob 50, compensation folded in.
	int32_t driveG = driveOn ? kDriveCompQ30 + (int32_t)(((int64_t)kDriveCompQ30 * driveParam) >> 30) : 0;

	int32_t bodyToneParam = std::clamp(paramFinalValues[params::LOCAL_DRUM_BODY_TONE], (int32_t)0, (int32_t)(1 << 30));
	bool bodyToneOn = bodyToneParam != 0;
	// The darkening one-pole's coefficient: 2^30 (the exact bypass) just above knob 0, down to 2^26 - a ~440 Hz
	// cutoff - at knob 50. Linear in the coefficient, so the cutoff falls fast at first and settles: a tone control.
	int32_t aBodyTone = bodyToneOn ? (1 << 30) - (int32_t)(((int64_t)bodyToneParam * 15) >> 4) : (1 << 30);

	// The click's noise-to-tone mix: 0 = the pure noise click, 2^30 = the click is purely the tone's waveform.
	int32_t clickToneMix = std::clamp(paramFinalValues[params::LOCAL_DRUM_CLICK_TONE], (int32_t)0, (int32_t)(1 << 30));
	bool clickToneOn = clickToneMix != 0;

	// --- the drum's fundamental: the note the drum was triggered with, moved by LOCAL_DRUM_TUNE. Every kit drum is
	// triggered at the same note, so without this the lowest frequency a drum voice could reach was that note's pitch
	// - far too high for a kick. The pitch drop below glides down *to* this fundamental, not to the triggered note.
	// TUNE arrives in 8.8 fixed point (semitones << 8); the table is indexed from 0 semitones, so index it at
	// tuneSemis + 36 and shift the 2^(36/12) = 8x back off to get a plain 2^(tuneSemis/12) in q24. ---
	int32_t tuneSemis = std::clamp(paramFinalValues[params::LOCAL_DRUM_TUNE] >> 8, (int32_t)-36, (int32_t)12);
	int32_t tuneRatio = kPitchDropRatioQ24[tuneSemis + 36] >> 3;
	uint32_t fundamentalIncrement = (uint32_t)multiply_32x32_rshift32_rounded((int32_t)baseIncrement, tuneRatio) << 8;

	// --- re-initialise the envelopes, the pitch drop and the tone's phase at the note's first block ---
	if (firstRender) {
		drum_.decayEnv = 1 << 30;
		drum_.noiseEnv = 1 << 30;
		drum_.clickEnv = clickOn ? (1 << 30) : 0;
		drum_.transEnv = transBoost;
		drum_.wireLow = 0;
		drum_.wireBand = 0;
		drum_.bodyState = 0;
		drum_.pitchDrop = kPitchDropRatioQ24[pdSemis];
		drum_.onset = kDrumOnsetSamples;
		// Every hit restarts the waveform from a defined point, exactly like the oscillator menu's retrigger-phase
		// reset - which noteOn applies only when that param is set, and it defaults to off, so a reused voice would
		// otherwise carry the previous hit's phase in and step, heard as a pop. Table-based types render from oscPos;
		// the analog types keep their own state, and the supersaw's side phases follow the new centre phase.
		unisonParts[0].sources[0].oscPos = getOscInitialPhaseForZero(sound.sources[0].oscType);
		if (sound.sources[0].oscType == OscType::SUPERSAW) {
			unisonParts[0].sources[0].oscAux.supersawPhases =
			    deluge::dsp::fixed::Supersaw::side_phases_from(unisonParts[0].sources[0].oscPos);
		}
	}

	// --- pitch drop: walk the envelope across the block, and use its average as this block's phase-increment
	// ratio. The drop is a per-note glide, so its guard is deliberately not adjustPitch's (a big drop on a low
	// note is meant to sweep up in frequency). ---
	int32_t pitchDrop = drum_.pitchDrop;
	uint32_t phaseIncrement = fundamentalIncrement;
	if (pitchDrop > (1 << 24) + 16) {
		int64_t sum = 0;
		int32_t atUnity = 0;
		for (int32_t i = 0; i < numSamples; i++) {
			if (pitchDrop <= (1 << 24) + 16) {
				atUnity = numSamples - i;
				break;
			}
			sum += pitchDrop;
			int32_t diff = pitchDrop - (1 << 24);
			pitchDrop = (1 << 24) + (int32_t)(((int64_t)diff * aDrop) >> 30);
		}
		drum_.pitchDrop = pitchDrop;
		int32_t pdAvg = (int32_t)((sum + (int64_t)atUnity * (1 << 24)) / numSamples);
		phaseIncrement = (uint32_t)multiply_32x32_rshift32_rounded((int32_t)fundamentalIncrement, pdAvg) << 8;
	}
	else {
		drum_.pitchDrop = pitchDrop; // already at (or below) the fundamental: no drop this block
	}

	// --- render the tone into a spare row, at the source's amplitude, ramped across the block ---
	// renderOsc() accumulates in vectors of 4, so clear numSamples rounded up to that. Row 2 is free in this mode:
	// it's mono (unison is forced to 1), so neither the FM path nor a subtractive stereo buffer touches it.
	int32_t* temp = spareRenderingBuffer[2];
	memset(temp, 0, ((numSamples + 3) & ~3) * sizeof(int32_t));

	if (toneAudible) {
		OscType toneType = sound.sources[0].oscType;
		// Only the basic oscillator types render without a wave table; anything else (wavetable, sample) falls
		// back to a sine, which is the one type that needs no extra state.
		switch (toneType) {
		case OscType::SINE:
		case OscType::TRIANGLE:
		case OscType::SQUARE:
		case OscType::ANALOG_SQUARE:
		case OscType::SAW:
		case OscType::ANALOG_SAW_2:
		case OscType::SUPERSAW:
			break;
		default:
			toneType = OscType::SINE;
			break;
		}

		uint32_t pulseWidth = (uint32_t)lshiftAndSaturate<1>(paramFinalValues[params::LOCAL_OSC_A_PHASE_WIDTH]);

		dsp::Oscillator::renderOsc(toneType, amplitudeStart, temp, temp + numSamples, numSamples, phaseIncrement,
		                           pulseWidth, &unisonParts[0].sources[0].oscPos, true, amplitudeIncrement, false, 0, 0,
		                           sound.oscRetriggerPhase[0], 0, 0, nullptr, &unisonParts[0].sources[0].oscAux);
	}

	// --- fused loop: decay the noise already in the buffer on its own envelope, add the tone on the body envelope,
	// add the click. Giving the noise its own decay (LOCAL_DRUM_NOISE_DECAY) is what lets a snare carry a short tone
	// under a longer noise "sizzle", and a hat be almost pure noise. ---
	int32_t decayEnv = drum_.decayEnv;
	int32_t noiseEnv = drum_.noiseEnv;
	int32_t clickEnv = drum_.clickEnv;
	int32_t transEnv = drum_.transEnv;
	int32_t onset = drum_.onset;
	int32_t wireLow = drum_.wireLow;
	int32_t wireBand = drum_.wireBand;
	int32_t bodyState = drum_.bodyState;

	int32_t* __restrict__ out = oscBuffer;
	int32_t const* __restrict__ tone = temp;
	for (int32_t i = 0; i < numSamples; i++) {
		decayEnv = multiply_32x32_rshift32(decayEnv, aDecay) << 2;
		noiseEnv = multiply_32x32_rshift32(noiseEnv, aNoiseDecay) << 2;
		// The noise and the click both start at full amplitude; ramping them in over the first kDrumOnsetSamples
		// samples keeps their note-on from stepping, which is what a white-noise step that large sounds like - a
		// pop. The tone is not ramped: its phase now restarts at a zero-crossing, so it has no step to hide.
		int32_t ramp = onset > 0 ? (kDrumOnsetSamples - onset) : kDrumOnsetSamples;
		int32_t toneRaw = *tone;
		int32_t toneSample = toneRaw;
		if (bodyToneOn) {
			// The tone body's darkening one-pole, y += k * (x - y): at knob 0+ k is 2^30 and this is the exact
			// bypass; as the knob rises the body loses its top, down to a ~440 Hz cutoff at knob 50. The state
			// starts at zero, which is where the tone's own restarted phase begins anyway.
			bodyState += multiply_32x32_rshift32(toneRaw - bodyState, aBodyTone) << 2;
			toneSample = bodyState;
		}
		int32_t noiseSample = *out;
		if (wireOn) {
			// The snare wire: a two-pole state-variable bandpass on the noise body (the Chamberlin form the
			// sound's SVF is built from, here mono and inline), fixed damping ~Q 2.5, center from the knob.
			// low/band carry across samples and blocks; the band output is what the noise envelope then shapes.
			int32_t lowNew = wireLow + (multiply_32x32_rshift32(wireBand, wireFcQ30) << 2);
			int32_t high = noiseSample - lowNew - (multiply_32x32_rshift32(wireBand, kWireDampingQ30) << 2);
			wireBand = (multiply_32x32_rshift32(high, wireFcQ30) << 2) + lowNew;
			wireLow = lowNew;
			noiseSample = wireBand;
		}
		// Each product is scaled back up by 2: smmul's >>32 turns the q30 envelopes into quarter-level, and the
		// <<2 puts the sum back at exactly the scale the noise pre-render and the tone arrive at. With the scaling
		// exact - and no makeup gain or compressor - this leaves the engine at the same level the other synth modes
		// render at, so the shared VCA and output loop treat it identically: same knobs, same loudness.
		int32_t sample;
		if (transEnv > kTransEnvFloor) {
			// The transient's burst rides on top of both body envelopes for its first few milliseconds. The q30
			// sum is done in unsigned and saturated, so the boost can never wrap: at knob 50 each body's attack
			// is at +100%, settling into the decays above as the burst fades.
			uint32_t toneEnvU = (uint32_t)decayEnv + (uint32_t)transEnv;
			uint32_t noiseEnvU = (uint32_t)noiseEnv + (uint32_t)transEnv;
			int32_t toneEnv = toneEnvU > 0x7FFFFFFF ? (int32_t)0x7FFFFFFF : (int32_t)toneEnvU;
			int32_t noiseEnvNow = noiseEnvU > 0x7FFFFFFF ? (int32_t)0x7FFFFFFF : (int32_t)noiseEnvU;
			sample = ((multiply_32x32_rshift32(noiseSample, noiseEnvNow) << 2) * ramp) >> 4;
			sample += multiply_32x32_rshift32(toneSample, toneEnv) << 2;
			transEnv = multiply_32x32_rshift32(transEnv, aTrans) << 2;
			if (transEnv < kTransEnvFloor) {
				transEnv = 0;
			}
		}
		else {
			sample = ((multiply_32x32_rshift32(noiseSample, noiseEnv) << 2) * ramp) >> 4;
			sample += multiply_32x32_rshift32(toneSample, decayEnv) << 2;
		}
		if (clickOn && clickEnv > kClickEnvFloor) {
			// The click's amplitude carries the same <<2, so it renders at exactly the scale of the common path's
			// noise pre-render - getNoise() * amplitude >> 32 - at the same level.
			int32_t clickAmp = multiply_32x32_rshift32(clickAmpBase, clickEnv) << 2;
			int32_t clickSrc;
			if (clickToneOn) {
				// The click's tonal component: crossfaded from the noise click toward the tone's raw waveform -
				// the 808 kick's pitched beater, a rimshot's ping. Both terms carry the click's own <<2, so the
				// mix is level-neutral; at knob 50 the click is purely tonal, following the tone's phase.
				clickSrc = (multiply_32x32_rshift32(getNoise(), (1 << 30) - clickToneMix) << 2)
				           + (multiply_32x32_rshift32(toneRaw, clickToneMix) << 2);
			}
			else {
				clickSrc = getNoise();
			}
			sample += (multiply_32x32_rshift32(clickSrc, clickAmp) * ramp) >> 4;
			clickEnv = multiply_32x32_rshift32(clickEnv, aClick) << 2;
		}
		if (driveOn) {
			// The output's soft clip: bodies, click and transient burst all go through the same saturation, so
			// the drive glues the whole hit and adds its harmonics where it compresses.
			sample = driveSample(sample, driveG);
		}
		if (onset > 0) {
			onset--;
		}
		*out++ = sample;
		tone++;
	}

	drum_.decayEnv = decayEnv;
	drum_.noiseEnv = noiseEnv;
	drum_.clickEnv = clickEnv;
	drum_.transEnv = transEnv;
	drum_.onset = onset;
	drum_.wireLow = wireLow;
	drum_.wireBand = wireBand;
	drum_.bodyState = bodyState;
}
