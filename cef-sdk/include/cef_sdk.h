#ifndef CEF_SDK_COMPAT_H
#define CEF_SDK_COMPAT_H

// Compatibility include for existing consumers. New code may include
// <cef_sdk/cef_sdk.h> directly.
#include "cef_sdk/cef_sdk.h"

// Legacy convenience: the original header exposed jsapi names globally.
// Keep that source compatibility only through this wrapper; the canonical
// <cef_sdk/cef_sdk.h> header leaves the namespace clean.
using namespace jsapi;

#endif  // CEF_SDK_COMPAT_H
