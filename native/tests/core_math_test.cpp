#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
#include "pipeline/DuplicateFrameDetector.hpp"
#include "pipeline/ColorGradingMath.hpp"
#include "pipeline/PipelineSupervisor.hpp"
#include "pipeline/FrameSlotPool.hpp"
#include "input/KmTranslator.hpp"
#include "input/Ps5InputMapper.hpp"
#include "updater/SemVer.hpp"

int main() {
    using namespace scamscaler::pipeline;
    using namespace scamscaler::input;
    using namespace scamscaler::updater;

    // 1. Bounded frame queue never exceeds capacity and counts dropped frames
    BoundedFrameQueue<int, 3> queue;
    queue.pushLatest(1);
    queue.pushLatest(2);
    queue.pushLatest(3);
    queue.pushLatest(4);
    assert(queue.droppedFrames() >= 1);
    auto popped = queue.pop();
    assert(popped.has_value());

    // 2. Duplicate frame detection locks 30-in-60 cadence with hysteresis
    DuplicateFrameDetector det;
    DuplicateConfig dcfg{};
    std::vector<std::uint8_t> frameA(64, 100);
    std::vector<std::uint8_t> frameAdup(64, 100);
    std::vector<std::uint8_t> frameB(64, 180);

    bool detected30 = false;
    for (int i = 0; i < 6; ++i) {
        auto dec = det.evaluate(frameA, frameAdup, dcfg);
        assert(dec.isDuplicate);
        if (dec.detected30FpsIn60Hz) detected30 = true;
    }
    assert(detected30);
    auto diffDec = det.evaluate(frameA, frameB, dcfg);
    assert(!diffDec.isDuplicate);

    // 3. Color grading neutrality and exposure behavior
    ColorGradingParams neutral{};
    Rgb px{0.5f, 0.5f, 0.5f};
    Rgb outNeutral = applyColorGradePixel(px, neutral);
    assert(std::fabs(outNeutral.r - 0.5f) < 0.002f);

    ColorGradingParams bright{};
    bright.exposureEv = 1.0f;
    Rgb outBright = applyColorGradePixel({0.25f, 0.25f, 0.25f}, bright);
    assert(outBright.r > 0.48f && outBright.r < 0.52f);

    // 4. Adaptive GTX 1060 supervisor steps down neural enhance before RIFE
    PipelineSupervisor sup;
    PipelineRuntimeConfig rcfg{};
    rcfg.neuralEnhanceEnabled = true;
    rcfg.model = RifeModelTier::V4_6;
    rcfg.internalHeight = 1080;
    auto fb = sup.evaluateFrameBudget(22.0, 2550, rcfg);
    assert(fb.downgraded);
    assert(!fb.nextConfig.neuralEnhanceEnabled);

    // 5. Mouse-to-stick translation deadzone, inversion & clamping
    KmTranslator km;
    MouseTranslationConfig mcfg{};
    auto idle = km.translateMouseDelta(0.0f, 0.0f, mcfg);
    assert(idle.rx == 0 && idle.ry == 0);
    auto rightMove = km.translateMouseDelta(25.0f, 0.0f, mcfg);
    assert(rightMove.rx > 0);
    km.resetSmoothing();
    mcfg.invertX = true;
    auto invMove = km.translateMouseDelta(25.0f, 0.0f, mcfg);
    assert(invMove.rx < 0);

    // 6. Strict stable-only SemVer parsing
    auto v100 = SemVer::parse("1.0.0");
    auto v110 = SemVer::parse("v1.1.0");
    auto vBeta = SemVer::parse("v2.0.0-beta.1");
    assert(v100.valid && v110.valid);
    assert(v110 > v100);
    assert(!vBeta.valid);

    // 7. PS5 keyboard/mouse -> DualSense mapping (no ViGEmBus driver needed)
    Ps5InputMapper mapper;
    assert(mapper.currentState() == Ps5ControllerState{});
    mapper.setKeyDown(Ps5InputMapper::KeyCode::W, true);
    mapper.setKeyDown(Ps5InputMapper::KeyCode::D, true);
    mapper.setKeyDown(Ps5InputMapper::KeyCode::Space, true);
    mapper.setMouseButtons(true, true);
    MouseTranslationConfig ps5MouseCfg{};
    mapper.applyMouseDelta(20.0f, -10.0f, ps5MouseCfg);
    const auto st = mapper.currentState();
    assert(st.leftX > 20000 && st.leftX < 25000);
    assert(st.leftY < -20000 && st.leftY > -25000);
    assert(st.l2 == 255 && st.r2 == 255);
    assert((st.buttons & static_cast<std::uint32_t>(Ps5Button::Cross)) != 0);
    assert(st.rightX > 0 && st.rightY < 0);
    mapper.reset();
    assert(mapper.currentState() == Ps5ControllerState{});

    std::cout << "All 7 ScamScaler C++20 core unit tests PASSED.\n";
    return 0;
}
