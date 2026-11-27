# VxCardBinder - executável principal

qt_add_executable(VxCardBinder WIN32
    main.cpp
    main_window.h
    main_window.cpp
)

target_compile_definitions(VxCardBinder PRIVATE
    VXCARDBINDER_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_options(VxCardBinder PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
    target_compile_definitions(VxCardBinder PRIVATE NOMINMAX)
endif()

target_link_libraries(VxCardBinder PRIVATE Qt6::Widgets)
