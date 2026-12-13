// SPDX-License-Identifier: GPL-3.0-only
// What the overlaid Parasites random_oscillator.h needs from Parasites' clouds/resources.h, without
// including that header: it shares the include guard CLOUDS_RESOURCES_H_ with eurorack's, so either
// copy would silently hide the other. Eurorack's tables (lut_window, lut_xfade_*, lut_sine_window_4096)
// are byte-identical in the two trees and come from eurorack. lut_raised_cos is extracted from the
// fetched Parasites resources.cc at configure time (upstream.cmake) into oliverb_resources.cc, which
// includes this header: without the extern declaration a namespace-scope const array has internal
// linkage and the link fails.
#ifndef TEXTURE_CLOUD_OLIVERB_RESOURCES_H_
#define TEXTURE_CLOUD_OLIVERB_RESOURCES_H_
#include "clouds/resources.h"

namespace clouds {
extern const float lut_raised_cos[];
} // namespace clouds
#define LUT_RAISED_COS_SIZE 257

#endif // TEXTURE_CLOUD_OLIVERB_RESOURCES_H_
