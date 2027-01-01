# For a device with little memory: leaves out what it rarely needs. Use it together with arm32.cmake.
# Every line is a choice. Whatever your device does need, switch on again with -D on the command line.
# Pages lose: WebCodecs, spoken text, XSLT, pictures in AVIF and JPEG XL, the colour profiles of pictures, automatic hyphens, glyphs
# drawn in SVG, and marks under misspelt words. WebRTC is off in WPE anyway.
# The program around it loses: the old interface libwpe, which Cog needs, screen readers, the inspector, WebDriver, and saving as MHTML.
foreach (without
    ENABLE_API_TESTS ENABLE_DOCUMENTATION ENABLE_INTROSPECTION ENABLE_LAYOUT_TESTS ENABLE_MINIBROWSER
    ENABLE_JOURNALD_LOG ENABLE_MEMORY_SAMPLER ENABLE_RESOURCE_USAGE ENABLE_SAMPLING_PROFILER
    ENABLE_REMOTE_INSPECTOR ENABLE_WEBDRIVER ENABLE_MHTML ENABLE_SPELLCHECK ENABLE_SPEECH_SYNTHESIS ENABLE_XSLT
    ENABLE_WEB_CODECS ENABLE_WEB_RTC ENABLE_WPE_LEGACY_API
    USE_ATK USE_ATSPI USE_AVIF USE_JPEGXL USE_LCMS USE_LIBBACKTRACE USE_LIBHYPHEN USE_SKIA_OPENTYPE_SVG USE_SYSPROF_CAPTURE)
    set(${without} OFF CACHE BOOL "")
endforeach ()
