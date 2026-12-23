#include "CppUTest/TestHarness.h"

#include "gui/waveform/sample_marker_nudge.h"

using namespace deluge::gui;

TEST_GROUP(SampleMarkerNudge){};

namespace {

// A typical sample: start 100, loop 200-300, end 400.
SampleMarkerPositions makeFullPositions() {
	return SampleMarkerPositions{100, 200, 300, 400};
}

} // namespace

// Fine steps divide the zoom by 32, and never drop below a single sample.
TEST(SampleMarkerNudge, FineNudgeStepIsColumnDividedBy32FlooredAtOne) {
	CHECK_EQUAL(1, sampleMarkerFineNudgeStep(1));
	CHECK_EQUAL(1, sampleMarkerFineNudgeStep(16));
	CHECK_EQUAL(1, sampleMarkerFineNudgeStep(31));
	CHECK_EQUAL(1, sampleMarkerFineNudgeStep(32));
	CHECK_EQUAL(2, sampleMarkerFineNudgeStep(64));
	CHECK_EQUAL(3, sampleMarkerFineNudgeStep(96));
	CHECK_EQUAL(32, sampleMarkerFineNudgeStep(1024));
	CHECK_EQUAL(int64_t{1} << 35, sampleMarkerFineNudgeStep(int64_t{1} << 40));
}

// Without neighbours close by, a fine nudge simply moves the marker.
TEST(SampleMarkerNudge, StartNudgesFreelyWhenNoOtherMarkerIsNear) {
	const SampleMarkerFineNudge result =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::START, 50, 500, false, false);
	CHECK(result.accepted);
	CHECK_EQUAL(150, result.newPos);
}

// A nudge may not carry a marker past one of its neighbours.
TEST(SampleMarkerNudge, NudgeCrossingNeighbourIsRejected) {
	// START would pass LOOP_START.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::START, 150, 500, false, false).accepted);
	// LOOP_START would pass LOOP_END.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_START, 150, 500, false, false).accepted);
	// LOOP_END would pass END.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_END, 150, 500, false, false).accepted);
	// END would pass LOOP_END.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::END, -150, 500, false, false).accepted);
}

// Landing exactly on a neighbour is rejected too - markers keep distinct positions.
TEST(SampleMarkerNudge, NudgeLandingExactlyOnNeighbourIsRejected) {
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::START, 100, 500, false, false).accepted);
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::END, -100, 500, false, false).accepted);
}

// Disabled loop markers (position 0) don't constrain anything.
TEST(SampleMarkerNudge, DisabledLoopMarkersDoNotConstrain) {
	// No loop at all: START is only bounded by END.
	const SampleMarkerFineNudge noLoop =
	    computeSampleMarkerFineNudge(SampleMarkerPositions{0, 0, 0, 500}, MarkerType::START, 400, 500, false, false);
	CHECK(noLoop.accepted);
	CHECK_EQUAL(400, noLoop.newPos);

	// LOOP_END disabled: LOOP_START is bounded by START and END only.
	const SampleMarkerFineNudge halfLoop = computeSampleMarkerFineNudge(SampleMarkerPositions{100, 200, 0, 500},
	                                                                    MarkerType::LOOP_START, 250, 500, false, false);
	CHECK(halfLoop.accepted);
	CHECK_EQUAL(450, halfLoop.newPos);

	// ...but START still bounds it from the left.
	CHECK(!computeSampleMarkerFineNudge(SampleMarkerPositions{100, 200, 0, 500}, MarkerType::LOOP_START, -150, 500,
	                                    false, false)
	           .accepted);
}

// Positions clamp at the bounds of the sample.
TEST(SampleMarkerNudge, PositionsClampAtSampleBounds) {
	const SampleMarkerFineNudge left =
	    computeSampleMarkerFineNudge(SampleMarkerPositions{50, 0, 0, 500}, MarkerType::START, -100, 500, false, false);
	CHECK(left.accepted);
	CHECK_EQUAL(0, left.newPos);

	const SampleMarkerFineNudge right =
	    computeSampleMarkerFineNudge(SampleMarkerPositions{50, 0, 0, 500}, MarkerType::END, 500, 500, false, false);
	CHECK(right.accepted);
	CHECK_EQUAL(500, right.newPos);
}

// Nudging a loop marker to 0 disables the loop, which skips the ordering checks.
TEST(SampleMarkerNudge, LoopStartNudgedToZeroDisablesLoop) {
	const SampleMarkerFineNudge result =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_START, -300, 500, false, false);
	CHECK(result.accepted);
	CHECK_EQUAL(0, result.newPos);

	// Stopping short of 0, but before START, is a crossing and rejected.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_START, -150, 500, false, false).accepted);
}

TEST(SampleMarkerNudge, LoopEndNudgedToZeroDisablesLoopWhenUnlocked) {
	const SampleMarkerFineNudge result =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_END, -400, 500, false, false);
	CHECK(result.accepted);
	CHECK_EQUAL(0, result.newPos);
}

// A locked loop is dragged as a unit: both markers move, and both are checked.
TEST(SampleMarkerNudge, LockedLoopMovesAsUnit) {
	const SampleMarkerFineNudge withinBounds =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_START, 50, 500, true, false);
	CHECK(withinBounds.accepted);
	CHECK_EQUAL(250, withinBounds.newPos);

	// LOOP_END would be dragged onto END.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_START, 100, 500, true, false).accepted);

	// Grabbing LOOP_END drags LOOP_START along too.
	const SampleMarkerFineNudge grabbedEnd =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_END, -50, 500, true, false);
	CHECK(grabbedEnd.accepted);
	CHECK_EQUAL(250, grabbedEnd.newPos);

	// A locked loop's end may not be dragged to 0 - writeValue() would silently refuse that.
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::LOOP_END, -300, 500, true, false).accepted);
}

// With extra scroll allowed, the end marker runs past the sample without an upper bound; every
// other marker is still bounded by the sample length.
TEST(SampleMarkerNudge, ExtraScrollOnlyUnboundsTheEndMarker) {
	const SampleMarkerFineNudge pastEnd =
	    computeSampleMarkerFineNudge(SampleMarkerPositions{0, 0, 0, 600}, MarkerType::END, 100, 500, false, true);
	CHECK(pastEnd.accepted);
	CHECK_EQUAL(700, pastEnd.newPos);

	const SampleMarkerFineNudge clampedEnd =
	    computeSampleMarkerFineNudge(SampleMarkerPositions{0, 0, 0, 600}, MarkerType::END, 100, 500, false, false);
	CHECK(clampedEnd.accepted);
	CHECK_EQUAL(500, clampedEnd.newPos);

	const SampleMarkerFineNudge clampedLoopEnd = computeSampleMarkerFineNudge(
	    SampleMarkerPositions{0, 0, 300, 600}, MarkerType::LOOP_END, 300, 500, false, true);
	CHECK(clampedLoopEnd.accepted);
	CHECK_EQUAL(500, clampedLoopEnd.newPos);
}

TEST(SampleMarkerNudge, InvalidMarkerTypesAreRejected) {
	CHECK(!computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::NONE, 10, 500, false, false).accepted);
	CHECK(
	    !computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::NOT_AVAILABLE, 10, 500, false, false).accepted);
}

// A zero delta leaves the marker where it is.
TEST(SampleMarkerNudge, ZeroDeltaKeepsPosition) {
	const SampleMarkerFineNudge result =
	    computeSampleMarkerFineNudge(makeFullPositions(), MarkerType::START, 0, 500, false, false);
	CHECK(result.accepted);
	CHECK_EQUAL(100, result.newPos);
}

// A max-size encoder delta at extreme zoom stays within int64 arithmetic.
TEST(SampleMarkerNudge, LargeZoomAndOffsetStayInInt64Range) {
	const int64_t delta = 127 * (int64_t{1} << 40) / kSampleMarkerFineNudgeDivisor;
	const SampleMarkerFineNudge result = computeSampleMarkerFineNudge(
	    SampleMarkerPositions{0, 0, 0, 1ll << 43}, MarkerType::START, delta, 1ll << 44, false, false);
	CHECK(result.accepted);
	CHECK_EQUAL(delta, result.newPos);
}
