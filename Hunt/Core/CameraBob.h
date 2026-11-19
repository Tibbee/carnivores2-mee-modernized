#pragma once

#include <algorithm>
#include <cmath>

class CameraBob
{
public:
    struct Frame {
        float height;
        bool footfall;
    };

    Frame Advance(int milliseconds, float forwardSpeed, float strafeSpeed, bool swimming)
    {
        const float movement = std::fabs(forwardSpeed) + std::fabs(strafeSpeed);
        const float target = swimming ? 20.0f : 22.0f * (std::min)(1.0f, movement);
        const float blend = 1.0f - std::exp(-static_cast<float>(milliseconds) / 85.0f);
        amplitude += (target - amplitude) * blend;

        // Use frame time and keep a bounded phase. The same phase carries
        // across land/water transitions, while each keeps its legacy rate.
        constexpr double peak = 1.5707963267948966;
        constexpr double cycle = 4.0 * peak;
        const double nextPeak = phase < peak ? peak : peak + cycle;
        const double advanced = phase + milliseconds / (swimming ? 360.0 : 80.0);
        phase = advanced < cycle ? advanced : std::fmod(advanced, cycle);

        // Follow the cycle crest so easing, braking, and stopping cannot
        // create extra sounds from changes in the camera height.
        const bool footfall = (swimming || movement > 0.0f) && advanced >= nextPeak;
        return {amplitude * static_cast<float>(std::sin(phase)), footfall};
    }

private:
    double phase = 0.0;
    float amplitude = 0.0f;
};

extern CameraBob g_CameraBob;
