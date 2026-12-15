#include <cef_sdk.h>

namespace {

void legacy_handler(void*,
                    ce_sdk_js_env*,
                    const ce_sdk_args&,
                    ce_sdk_result& result,
                    ce_sdk_exception&) {
    result.set(true);
}

CE_SDK_REGISTER("legacy", legacy_handler, true,
                CE_SDK_PARAM("enabled", CE_T_BOOL));

}  // namespace
