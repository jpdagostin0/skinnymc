# Packs the monochrome Material icons in atlas/ into a single SVG atlas: each icon becomes a <g id="name"> cell
# on a grid. ui/Icons.cpp renders cells by element id and tints them with the palette, so one atlas serves both
# light and dark schemes. The coloured logos next to this file are shipped as-is.
#
# Defines ICON_ATLAS_QRC, the resource file to pass to qt_add_resources (registers as Q_INIT_RESOURCE(icons)).

set(_icons_dir "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons")
set(_cell 24)
set(_columns 8)

file(GLOB _atlas_sources CONFIGURE_DEPENDS "${_icons_dir}/atlas/*.svg")
list(SORT _atlas_sources)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_atlas_sources})

set(_cells "")
set(_index 0)
foreach(_source IN LISTS _atlas_sources)
    get_filename_component(_name "${_source}" NAME_WE)
    file(READ "${_source}" _svg)
    string(REGEX REPLACE "^.*<svg[^>]*>" "" _svg "${_svg}")
    string(REGEX REPLACE "</svg>.*$" "" _svg "${_svg}")
    math(EXPR _x "(${_index} % ${_columns}) * ${_cell}")
    math(EXPR _y "(${_index} / ${_columns}) * ${_cell}")
    # the transparent rect pins each cell's bounds to the full 24x24 so icons keep their padding
    string(APPEND _cells "<g id=\"${_name}\" transform=\"translate(${_x} ${_y})\"><rect width=\"${_cell}\" height=\"${_cell}\" fill=\"none\"/>${_svg}</g>\n")
    math(EXPR _index "${_index} + 1")
endforeach()

math(EXPR _rows "(${_index} + ${_columns} - 1) / ${_columns}")
math(EXPR _width "${_columns} * ${_cell}")
math(EXPR _height "${_rows} * ${_cell}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/icons/atlas.svg" CONTENT
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"${_width}\" height=\"${_height}\" viewBox=\"0 0 ${_width} ${_height}\">\n${_cells}</svg>\n"
    @ONLY)

file(GLOB _logos CONFIGURE_DEPENDS "${_icons_dir}/*.svg" "${_icons_dir}/*.png")
list(SORT _logos)
set(_files "        <file alias=\"atlas.svg\">${CMAKE_CURRENT_BINARY_DIR}/icons/atlas.svg</file>\n")
foreach(_logo IN LISTS _logos)
    get_filename_component(_alias "${_logo}" NAME)
    string(APPEND _files "        <file alias=\"${_alias}\">${_logo}</file>\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/icons/icons.qrc" CONTENT
    "<!DOCTYPE RCC>\n<RCC version=\"1.0\">\n    <qresource prefix=\"/icons\">\n${_files}    </qresource>\n</RCC>\n"
    @ONLY)
set(ICON_ATLAS_QRC "${CMAKE_CURRENT_BINARY_DIR}/icons/icons.qrc")
