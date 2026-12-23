# Generate a .cc that embeds license texts.
# Inputs (set via cmake -D ... -P):
#   OUTPUT:   path to write the generated .cc
#   LICENSES: semicolon-separated list of <name>=<path>, shown in this order

set(content "// Auto-generated -- do not edit. See monitor/cmake/embed_licenses.cmake.\n")
string(APPEND content "#include \"bundled_licenses.h\"\n\n")
string(APPEND content "namespace rtm\n{\n")

set(entries "")
foreach(license IN LISTS LICENSES)
    string(REGEX MATCH "^([^=]+)=(.+)$" matched "${license}")
    set(name "${CMAKE_MATCH_1}")
    set(path "${CMAKE_MATCH_2}")
    string(MAKE_C_IDENTIFIER "${name}" sym)
    file(READ "${path}" body)
    string(APPEND content "    static char const text_${sym}[] = R\"RTM_LICENSE(${body})RTM_LICENSE\";\n\n")
    string(APPEND entries "        { \"${name}\", text_${sym} },\n")
endforeach()

string(APPEND content "    static BundledLicense const table[] = {\n${entries}    };\n\n")
string(APPEND content "    std::span<BundledLicense const> bundled_licenses()\n    {\n        return table;\n    }\n")
string(APPEND content "}\n")

file(WRITE "${OUTPUT}" "${content}")
