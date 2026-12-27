/**
 * @file test_iq_sample.cpp
 * @brief Unit tests for the IqSample value type.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 05.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "iq_sample.h"

namespace {
    struct IqSampleTestCase {
        std::string_view name;
        rpitx::dsp::IqSample createdIqSample;
        float expectedI{};
        float expectedQ{};
    };

    /**
     * @brief Render an IqSampleTestCase as its human-readable name and expected I/Q values
     *        for gtest listings and failure messages.
     */
    void PrintTo(const IqSampleTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {i=" << testCase.expectedI << ", q=" << testCase.expectedQ << "}";
    }

    /**
     * @brief Build the parametric test cases covering IqSample construction variants.
     */
    std::vector<IqSampleTestCase> makeIqSampleTestCases() {
        return {
            IqSampleTestCase{.name            = "DefaultZeroes",
                             .createdIqSample = rpitx::dsp::IqSample{},
                             .expectedI       = 0.0F,
                             .expectedQ       = 0.0F},
            IqSampleTestCase{.name            = "PositiveAndNegative",
                             .createdIqSample = rpitx::dsp::IqSample{.i = 0.25F, .q = -0.5F},
                             .expectedI       = 0.25F,
                             .expectedQ       = -0.5F},
            IqSampleTestCase{.name            = "BothNegative",
                             .createdIqSample = rpitx::dsp::IqSample{.i = -0.125F, .q = -0.875F},
                             .expectedI       = -0.125F,
                             .expectedQ       = -0.875F},
            IqSampleTestCase{.name            = "HighPrecisionMixedSigns",
                             .createdIqSample = rpitx::dsp::IqSample{.i = 1.234567F, .q = -7.654321F},
                             .expectedI       = 1.234567F,
                             .expectedQ       = -7.654321F},
            IqSampleTestCase{.name            = "WideMagnitudeRange",
                             .createdIqSample = rpitx::dsp::IqSample{.i = 1.0e-6F, .q = -1.0e3F},
                             .expectedI       = 1.0e-6F,
                             .expectedQ       = -1.0e3F},
        };
    }
}  // namespace

class IqSampleTest : public ::testing::TestWithParam<IqSampleTestCase> {};

/**
 * @brief Verify that the constructed IqSample carries the expected I/Q components.
 */
TEST_P(IqSampleTest, StoresProvidedComponents) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(testCase.createdIqSample.i, testCase.expectedI);
    EXPECT_FLOAT_EQ(testCase.createdIqSample.q, testCase.expectedQ);
}

INSTANTIATE_TEST_SUITE_P(ConstructionVariants, IqSampleTest, ::testing::ValuesIn(makeIqSampleTestCases()),
                         [](const ::testing::TestParamInfo<IqSampleTestCase>& info) {
                             return std::string{info.param.name};
                         });
