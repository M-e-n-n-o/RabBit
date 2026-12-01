project(ModelConverter VERSION 0.0.1)

set(MC_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(RB_MODEL_CONVERTER_DIR "${MC_DIR}" CACHE INTERNAL "")

# Adds a static model converter library. All parsing of model data lives in here.
# The lib has to be compiled with the same math types as everything that includes LoadedTypes.h, so every
# configuration gets its own target. TYPES_HEADER (optional) is the header that maps the math types, see LoadedTypes.h
function(AddModelConverterLib TARGET_NAME)
    cmake_parse_arguments(ARG "" "TYPES_HEADER" "" ${ARGN})

    set(DIR "${RB_MODEL_CONVERTER_DIR}")
    set(UFBX_DIR "${DIR}/../../external/ufbx")

    file(GLOB_RECURSE LIB_SRC_FILES CONFIGURE_DEPENDS
        "${DIR}/include/*.h"
        "${DIR}/src/*.h"
        "${DIR}/src/*.cpp"
    )

    add_library(${TARGET_NAME} STATIC ${LIB_SRC_FILES} "${UFBX_DIR}/ufbx.c")

    target_include_directories(${TARGET_NAME}
        PUBLIC
            "${DIR}/include"
        PRIVATE
            "${DIR}/src"
            "${DIR}/../utils"
            "${UFBX_DIR}"
    )

    if(ARG_TYPES_HEADER)
        target_compile_definitions(${TARGET_NAME} PUBLIC RB_MODELCONVERTER_TYPES_HEADER="${ARG_TYPES_HEADER}")
    endif()
endfunction()

# Standalone lib (packed math types)
AddModelConverterLib(ModelConverterLib)

add_executable(ModelConverter "${MC_DIR}/src/Main.cpp")
target_include_directories(ModelConverter PRIVATE "${MC_DIR}/../utils")
target_compile_definitions(ModelConverter PRIVATE RB_MODELCONVERTER_EXECUTABLE) # Main.cpp is only compiled in for the exe
target_compile_definitions(ModelConverter PRIVATE RB_TEXTURECONVERTER_PATH="$<TARGET_FILE:TextureConverter>") # Used by -convertTextures
target_link_libraries(ModelConverter PRIVATE ModelConverterLib)
add_dependencies(ModelConverter TextureConverter)
