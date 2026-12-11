# 설치 · export. 빌드 트리와 설치 트리가 같은 타깃 이름 (Afferoryta::<Module>, Afferoryta::Afferoryta, Afferoryta::C) 을 쓴다.
# 형제 SDK (Thesoryta · Serivexa) 와 같은 배치: include/ lib/ bin/ lib/cmake/Afferoryta/{consumer/} docs/ LICENSE.

set(AFFERORYTA_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/Afferoryta")

get_property(_afferoryta_targets GLOBAL PROPERTY AFFERORYTA_BUILT_TARGETS)
get_property(_afferoryta_integrations GLOBAL PROPERTY AFFERORYTA_INTEGRATION_TARGETS)
install(TARGETS ${_afferoryta_targets} AfferorytaAll ${_afferoryta_integrations}
    EXPORT AfferorytaTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Development
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

foreach(_module IN LISTS AFFERORYTA_ENABLED_MODULES)
    afferoryta_module_dir(${_module} _dir)
    if(EXISTS "${PROJECT_SOURCE_DIR}/include/afferoryta/${_dir}")
        install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/afferoryta/${_dir}"
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/afferoryta" COMPONENT Development
            FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h")
    endif()
endforeach()
install(FILES "${AFFERORYTA_GENERATED_INCLUDE_DIR}/afferoryta/core/Version.hpp"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/afferoryta/core" COMPONENT Development)
if(TARGET AfferorytaC)
    # C ABI 헤더는 FFI 모듈 디렉터리에 있다 (C 소비자는 C++ 헤더 없이 이것만 쓴다)
    install(FILES "${PROJECT_SOURCE_DIR}/include/afferoryta/ffi/afferoryta.h"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/afferoryta/ffi" COMPONENT Development)
endif()

if(MSVC)
    install(DIRECTORY "${PROJECT_BINARY_DIR}/pdb/$<CONFIG>/"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Symbols
        FILES_MATCHING PATTERN "*.pdb")
    if(TARGET AfferorytaC)
        install(FILES "$<TARGET_PDB_FILE:AfferorytaC>" DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Symbols OPTIONAL)
    endif()
endif()

install(EXPORT AfferorytaTargets
    NAMESPACE Afferoryta::
    DESTINATION "${AFFERORYTA_CMAKE_INSTALL_DIR}"
    COMPONENT Development)

set(AFFERORYTA_INSTALLED_MODULES ${AFFERORYTA_ENABLED_MODULES})
get_property(_afferoryta_have_serivexa GLOBAL PROPERTY AFFERORYTA_HAVE_SERIVEXA)
set(AFFERORYTA_HAVE_SERIVEXA "${_afferoryta_have_serivexa}")
set(AFFERORYTA_HAVE_C "")
if(TARGET AfferorytaC)
    set(AFFERORYTA_HAVE_C ON)
endif()
list(JOIN AFFERORYTA_AXIONTELA_COMPONENTS " " AFFERORYTA_AXIONTELA_COMPONENTS_STR)
configure_package_config_file(cmake/AfferorytaConfig.cmake.in
    "${PROJECT_BINARY_DIR}/AfferorytaConfig.cmake"
    INSTALL_DESTINATION "${AFFERORYTA_CMAKE_INSTALL_DIR}")
# 0.x: MINOR 가 같아야 호환 (ABI 인라인 네임스페이스 abi_v0_<minor>)
write_basic_package_version_file("${PROJECT_BINARY_DIR}/AfferorytaConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion)
install(FILES
    "${PROJECT_BINARY_DIR}/AfferorytaConfig.cmake"
    "${PROJECT_BINARY_DIR}/AfferorytaConfigVersion.cmake"
    DESTINATION "${AFFERORYTA_CMAKE_INSTALL_DIR}"
    COMPONENT Development)

install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION "." COMPONENT Development)
install(FILES README.md CHANGELOG.md ROADMAP.md DESTINATION "docs" COMPONENT Development)
install(DIRECTORY docs/ DESTINATION "docs" COMPONENT Development FILES_MATCHING PATTERN "*.md")
# 소비자가 PACKAGE 모드로 Afferoryta (+ Axiontela) 를 받는 도구
install(FILES packaging/consumer/AfferorytaDependency.cmake cmake/AxiontelaDependency.cmake axiontela.lock.json
    DESTINATION "${AFFERORYTA_CMAKE_INSTALL_DIR}/consumer" COMPONENT Development)

include(cmake/AfferorytaPlatformId.cmake)
afferoryta_platform_id(_afferoryta_platform)
string(REGEX MATCH "^[a-z]+" _afferoryta_os "${_afferoryta_platform}")
string(REGEX REPLACE "^[a-z]+-([a-z0-9_]+)-.*$" "\\1" _afferoryta_arch "${_afferoryta_platform}")
if(MSVC)
    set(_afferoryta_is_msvc 1)
else()
    set(_afferoryta_is_msvc "")
endif()
file(WRITE "${PROJECT_BINARY_DIR}/CMakeFiles/afferoryta-package-info.txt"
"VERSION=${PROJECT_VERSION}
PLATFORM=${_afferoryta_platform}
OS=${_afferoryta_os}
ARCH=${_afferoryta_arch}
COMPILER_ID=${CMAKE_CXX_COMPILER_ID}
COMPILER_VERSION=${CMAKE_CXX_COMPILER_VERSION}
ABI_TAG=${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
C_API_VERSION=1
GIT_COMMIT=${AFFERORYTA_GIT_COMMIT}
MODULES=${AFFERORYTA_ENABLED_MODULES}
INTEGRATIONS=${_afferoryta_integrations}
MSVC=${_afferoryta_is_msvc}
AXIONTELA_VERSION=${AFFERORYTA_AXIONTELA_VERSION}
AXIONTELA_MODE=${AFFERORYTA_AXIONTELA_MODE}
AXIONTELA_COMPONENTS=${AFFERORYTA_AXIONTELA_COMPONENTS}
")
