#include <cef_sdk/cef_sdk.h>

int main() {
    // Referencing an exported symbol verifies both the installed public
    // headers and the configuration-specific import library.
    const auto do_work = &ce_sdk_do_work;
    return do_work == nullptr ? 1 : 0;
}
