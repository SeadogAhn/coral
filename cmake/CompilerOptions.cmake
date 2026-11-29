include(CheckCXXCompilerFlag)
include(CheckIPOSupported)

function(coral_apply_compiler_options target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4
            /wd4251
            /wd4275
            /utf-8
            /permissive-
            /Zc:__cplusplus
            /EHsc
            $<$<CONFIG:Release>:/O2 /Oi /Ot>
            $<$<CONFIG:RelWithDebInfo>:/O2 /Zi>
        )
        target_compile_definitions(${target_name} PRIVATE
            _CRT_SECURE_NO_WARNINGS
            NOMINMAX
            WIN32_LEAN_AND_MEAN
            $<$<CONFIG:Debug>:_DEBUG>
        )
        if(CORAL_ENABLE_NATIVE_OPT)
            check_cxx_compiler_flag("/arch:AVX2" CORAL_MSVC_HAS_AVX2)
            if(CORAL_MSVC_HAS_AVX2)
                target_compile_options(${target_name} PRIVATE $<$<CONFIG:Release>:/arch:AVX2>)
            endif()
        endif()
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wno-unused-parameter
            $<$<CONFIG:Debug>:-g -O0>
            $<$<CONFIG:Release>:-O3>
            $<$<CONFIG:RelWithDebInfo>:-O2 -g>
        )
        target_compile_definitions(${target_name} PRIVATE
            _FILE_OFFSET_BITS=64
            $<$<CONFIG:Debug>:_DEBUG>
        )
        if(CORAL_ENABLE_NATIVE_OPT)
            check_cxx_compiler_flag("-march=native" CORAL_CXX_HAS_MARCH_NATIVE)
            if(CORAL_CXX_HAS_MARCH_NATIVE)
                target_compile_options(${target_name} PRIVATE $<$<CONFIG:Release>:-march=native>)
            endif()
        endif()
    endif()

    if(CORAL_ENABLE_LTO)
        check_ipo_supported(RESULT CORAL_IPO_SUPPORTED OUTPUT CORAL_IPO_ERROR)
        if(CORAL_IPO_SUPPORTED)
            set_property(TARGET ${target_name} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
            set_property(TARGET ${target_name} PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
        endif()
    endif()
endfunction()
