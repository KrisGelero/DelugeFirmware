/// @file
/// @brief Pure math for fine-nudging sample markers in the waveform editor.
///
/// Nothing here touches the engine or hardware, so it's covered by the host unit tests
/// (tests/unit/sample_marker_nudge_tests.cpp).

#pragma once

#include "definitions_cxx.hpp"

#include <cstdint>

namespace deluge::gui {

/// A fine nudge moves a marker by 1/kSampleMarkerFineNudgeDivisor of the current zoom
/// (samples per screen column), never less than a single sample.
constexpr int32_t kSampleMarkerFineNudgeDivisor = 32;

/// @brief Samples moved by one fine-mode encoder event: 1/32 of a column, floored at 1 sample.
constexpr int64_t sampleMarkerFineNudgeStep(int64_t xZoom) {
	int64_t step = xZoom / kSampleMarkerFineNudgeDivisor;
	return step < 1 ? 1 : step;
}

/// The four marker positions of the sample being edited, in samples. A loop position of 0 means the
/// loop is disabled; audio clips pass 0 for both loop positions.
struct SampleMarkerPositions {
	int64_t startPos;
	int64_t loopStartPos;
	int64_t loopEndPos;
	int64_t endPos;
};

/// Outcome of a proposed fine nudge.
struct SampleMarkerFineNudge {
	/// True when the nudge is allowed; @p newPos is then the nudged marker's new position, in samples.
	bool accepted;
	int64_t newPos;
};

/// @brief Computes the new position of @p markerType after a fine nudge of @p deltaSamples samples.
///
/// @p deltaSamples is the encoder offset multiplied by sampleMarkerFineNudgeStep(). The nudge is
/// rejected when the marker would cross or coincide with another marker. Otherwise the position is
/// clamped to [0, sampleLengthInSamples], except for the end marker with @p extraScrollAllowed,
/// which moves right with no upper bound. When @p loopLocked and a loop marker is nudged, its
/// partner is dragged along and both are checked as a unit against the stationary markers; a locked
/// loop's end may not be dragged to 0, which writeValue() would silently refuse. Nudging a loop
/// marker to 0 disables the loop, and skips the ordering checks for that marker.
[[nodiscard]] inline SampleMarkerFineNudge computeSampleMarkerFineNudge(SampleMarkerPositions positions,
                                                                        MarkerType markerType, int64_t deltaSamples,
                                                                        int64_t sampleLengthInSamples, bool loopLocked,
                                                                        bool extraScrollAllowed) {

	// The markers that move: the selected one, plus - when the loop is locked - its partner.
	struct MovingMarker {
		MarkerType type;
		int64_t newPos;
	};
	MovingMarker moving[2];
	int32_t numMoving = 0;

	int64_t oldPos;
	switch (markerType) {
	case MarkerType::START:
		oldPos = positions.startPos;
		break;
	case MarkerType::LOOP_START:
		oldPos = positions.loopStartPos;
		break;
	case MarkerType::LOOP_END:
		oldPos = positions.loopEndPos;
		break;
	case MarkerType::END:
		oldPos = positions.endPos;
		break;
	default:
		return {false, 0};
	}

	int64_t proposed = oldPos + deltaSamples;
	if (proposed < 0) {
		proposed = 0;
	}
	// With extra scroll allowed (audio clips, or stretch repeat), the end marker may run past the
	// end of the sample; every other marker is bounded by it.
	if (!(extraScrollAllowed && markerType == MarkerType::END) && proposed > sampleLengthInSamples) {
		proposed = sampleLengthInSamples;
	}

	moving[numMoving++] = {markerType, proposed};
	if (loopLocked && markerType == MarkerType::LOOP_START) {
		moving[numMoving++] = {MarkerType::LOOP_END, positions.loopEndPos + deltaSamples};
	}
	else if (loopLocked && markerType == MarkerType::LOOP_END) {
		moving[numMoving++] = {MarkerType::LOOP_START, positions.loopStartPos + deltaSamples};
	}

	// The stationary markers: start and end always exist; a loop marker only constrains while set,
	// and the markers that move are checked against what's left, not against themselves.
	struct StationaryMarker {
		MarkerType type;
		int64_t pos;
	};
	StationaryMarker stationary[4];
	int32_t numStationary = 0;

	auto addStationary = [&](MarkerType type, int64_t pos) {
		for (int32_t i = 0; i < numMoving; i++) {
			if (moving[i].type == type) {
				return;
			}
		}
		if ((type == MarkerType::LOOP_START || type == MarkerType::LOOP_END) && pos == 0) {
			return; // loop disabled
		}
		stationary[numStationary++] = {type, pos};
	};
	addStationary(MarkerType::START, positions.startPos);
	addStationary(MarkerType::LOOP_START, positions.loopStartPos);
	addStationary(MarkerType::LOOP_END, positions.loopEndPos);
	addStationary(MarkerType::END, positions.endPos);

	for (int32_t i = 0; i < numMoving; i++) {
		const bool isLoopMarker = moving[i].type == MarkerType::LOOP_START || moving[i].type == MarkerType::LOOP_END;

		// A loop marker dragged to 0 disables the loop, leaving nothing to order against...
		if (isLoopMarker && moving[i].newPos == 0) {
			// ...except that a locked loop's end can't be dragged to 0: writeValue() would silently
			// refuse it, leaving the encoder apparently dead.
			if (loopLocked && moving[i].type == MarkerType::LOOP_END) {
				return {false, 0};
			}
			continue;
		}

		for (int32_t s = 0; s < numStationary; s++) {
			// Markers keep their order, and may not share a position.
			const bool movedIsLeftOfStationary =
			    static_cast<int32_t>(moving[i].type) < static_cast<int32_t>(stationary[s].type);
			if (movedIsLeftOfStationary ? moving[i].newPos >= stationary[s].pos
			                            : moving[i].newPos <= stationary[s].pos) {
				return {false, 0};
			}
		}
	}

	return {true, proposed};
}

} // namespace deluge::gui
