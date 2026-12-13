cmake_minimum_required(VERSION 3.24)
project(BF2OpenALSpatialProxy LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The BF2 OpenAL proxy is Windows-only")
endif()
if(NOT PROXY_EXPORTS_DEF OR NOT EXISTS "${PROXY_EXPORTS_DEF}")
    message(FATAL_ERROR "Set PROXY_EXPORTS_DEF to the generated module definition file")
endif()
if(NOT PROXY_FORWARDERS_CPP OR NOT EXISTS "${PROXY_FORWARDERS_CPP}")
    message(FATAL_ERROR "Set PROXY_FORWARDERS_CPP to the generated forwarding stubs")
endif()

add_library(BF2OpenAL SHARED proxy.cpp "${PROXY_FORWARDERS_CPP}" "${PROXY_EXPORTS_DEF}")
target_compile_features(BF2OpenAL PRIVATE cxx_std_17)
target_compile_definitions(BF2OpenAL PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(BF2OpenAL PRIVATE /W4 /EHsc)
target_link_options(BF2OpenAL PRIVATE /Brepro)
set_target_properties(BF2OpenAL PROPERTIES
    PREFIX ""
    OUTPUT_NAME "BF2OpenAL"
    CXX_VISIBILITY_PRESET "default"
)

option(BUILD_PROXY_LOOPBACK_SMOKE "Build the local API behavior smoke program" OFF)
if(BUILD_PROXY_LOOPBACK_SMOKE)
    add_executable(proxy-loopback-smoke ../2d-stereo-direct-proxy/loopback-smoke.cpp)
    target_compile_features(proxy-loopback-smoke PRIVATE cxx_std_17)
    target_compile_definitions(proxy-loopback-smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(proxy-loopback-smoke PRIVATE /W4 /EHsc)

    add_executable(mapped-audio-fixture mapped-local-mono-fixture.cpp)
    target_compile_features(mapped-audio-fixture PRIVATE cxx_std_17)
    target_compile_definitions(mapped-audio-fixture PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(mapped-audio-fixture PRIVATE /W4 /EHsc)

    add_executable(role-policy-fixture role-policy-fixture.cpp)
    target_compile_features(role-policy-fixture PRIVATE cxx_std_17)
    target_compile_definitions(role-policy-fixture PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(role-policy-fixture PRIVATE /W4 /EHsc)

    add_executable(backend-binding-fixture backend-binding-fixture.cpp)
    target_compile_features(backend-binding-fixture PRIVATE cxx_std_17)
    target_compile_definitions(backend-binding-fixture PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(backend-binding-fixture PRIVATE /W4 /EHsc)

endif()
