// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "md_subscriber.h"

#include "../../common/capture_app.h"

namespace okx
{
    using capture_config = capture::app_config<md_subscriber_config>;
    NOM_JCONFIG(capture_config, log, app_control, md_subscriber, md_sink)
} // namespace okx

int main(int argc, char** argv)
{
    return capture::run<okx::capture_config, okx::md_subscriber>(argc, argv, "okx_md_capture");
}
