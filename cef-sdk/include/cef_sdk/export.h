#ifndef CEF_SDK_EXPORT_H
#define CEF_SDK_EXPORT_H

#if defined(_WIN32)
  #if defined(CE_SDK_BUILD)
    #define CE_SDK_API __declspec(dllexport)
  #else
    #define CE_SDK_API __declspec(dllimport)
  #endif
#else
  #define CE_SDK_API __attribute__((visibility("default")))
#endif

#endif  // CEF_SDK_EXPORT_H
