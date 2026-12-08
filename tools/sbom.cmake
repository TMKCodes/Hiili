# The Software Bill of Materials of a Hiili package (Cyber Resilience Act, Annex I Part II (1); see docs/cra/), as CycloneDX 1.6
# JSON. The packaging scripts run it after the build; it needs nothing but CMake:
#
#   cmake -DPRODUCT=client|server -DVERSION=1.7.1-cd402e6 -DOUT=dist/Hiili/sbom.cdx.json -DEXE=dist/Hiili/Hiili.exe
#         [-DPACKAGE_DIR=dist/Hiili] [-DGLFW_HEADER=.../GLFW/glfw3.h] [-DGLM_HEADER=.../glm/detail/setup.hpp]
#         [-DCOMPILER=c++] -P tools/sbom.cmake
#
# Every library built into the program is listed with the version read from its own sources under external/ (so the bill
# follows an upgrade by itself), its licence and a package URL. Libraries the package brings as files (a DLL or a lib/*.so)
# are listed with their SHA-256. Keep the list below in step with CMakeLists.txt and THIRD-PARTY-NOTICES.txt when a library
# comes or goes.
cmake_minimum_required(VERSION 3.11)

foreach(required PRODUCT VERSION OUT EXE)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "sbom.cmake needs -D${required}=...")
  endif()
endforeach()
if(NOT PRODUCT STREQUAL "client" AND NOT PRODUCT STREQUAL "server")
  message(FATAL_ERROR "PRODUCT must be client or server")
endif()
if(NOT EXISTS "${EXE}")
  message(FATAL_ERROR "No program at ${EXE}")
endif()
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(EXT "${ROOT}/external")

# ---- Versions, from the sources
# The first match of regex in file (its first group), else fallback.
function(version_from out file regex fallback)
  set(found "${fallback}")
  if(EXISTS "${file}")
    file(STRINGS "${file}" lines REGEX "${regex}" LIMIT_COUNT 1)
    if(lines)
      list(GET lines 0 line)
      string(REGEX REPLACE ".*${regex}.*" "\\1" found "${line}")
    endif()
  endif()
  set(${out} "${found}" PARENT_SCOPE)
endfunction()
# MAJOR.MINOR.PATCH from three #defines.
function(version_from_defines out file major minor patch fallback)
  version_from(a "${file}" "#define ${major}[ \t]+([0-9]+)" "")
  version_from(b "${file}" "#define ${minor}[ \t]+([0-9]+)" "")
  version_from(c "${file}" "#define ${patch}[ \t]+([0-9]+)" "")
  if(a STREQUAL "" OR b STREQUAL "" OR c STREQUAL "")
    set(${out} "${fallback}" PARENT_SCOPE)
  else()
    set(${out} "${a}.${b}.${c}" PARENT_SCOPE)
  endif()
endfunction()

version_from_defines(V_ENET "${EXT}/enet/include/enet/enet.h" ENET_VERSION_MAJOR ENET_VERSION_MINOR ENET_VERSION_PATCH "unknown")
version_from_defines(V_JSON "${EXT}/tinygltf/json.hpp" NLOHMANN_JSON_VERSION_MAJOR NLOHMANN_JSON_VERSION_MINOR NLOHMANN_JSON_VERSION_PATCH "unknown")
version_from(V_STB "${EXT}/stb/stb_image.h" "stb_image - v([0-9.]+)" "unknown")
version_from(V_GLTF "${EXT}/tinygltf/tiny_gltf.h" "Version: - v([0-9.]+[0-9])" "unknown")
version_from(V_SECP "${EXT}/secp256k1/CMakeLists.txt" "  VERSION ([0-9]+\.[0-9]+\.[0-9]+)" "unknown")
version_from(V_BLAKE3 "${EXT}/blake3/blake3.h" "BLAKE3_VERSION_STRING \"([0-9.]+)\"" "unknown")
version_from(V_ARGON2 "${EXT}/argon2/CHANGELOG.md" "# ([0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9])" "unknown")
version_from(V_MONO "${EXT}/monocypher/monocypher.h" "Monocypher version ([^ ]+)" "unknown")
if(V_MONO STREQUAL "__git__")
  # A copy from the repository, not a release (its API is the 4.x one).
  set(V_MONO "4.x-git")
endif()
# tinyobjloader keeps no version in its header: the bundled copy is the 2.0 API.
set(V_TOBJ "2.x")
foreach(header GLFW_HEADER GLM_HEADER)
  if(NOT DEFINED ${header})
    set(${header} "")
  endif()
endforeach()
if(GLFW_HEADER STREQUAL "" AND EXISTS "/usr/include/GLFW/glfw3.h")
  set(GLFW_HEADER "/usr/include/GLFW/glfw3.h")
endif()
if(GLM_HEADER STREQUAL "" AND EXISTS "/usr/include/glm/detail/setup.hpp")
  set(GLM_HEADER "/usr/include/glm/detail/setup.hpp")
endif()
version_from_defines(V_GLFW "${GLFW_HEADER}" GLFW_VERSION_MAJOR GLFW_VERSION_MINOR GLFW_VERSION_REVISION "unknown")
version_from_defines(V_GLM "${GLM_HEADER}" GLM_VERSION_MAJOR GLM_VERSION_MINOR GLM_VERSION_PATCH "unknown")
set(V_GCC "unknown")
if(DEFINED COMPILER AND NOT COMPILER STREQUAL "")
  execute_process(COMMAND "${COMPILER}" -dumpfullversion OUTPUT_VARIABLE dumped OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE failed ERROR_QUIET)
  if(NOT failed AND dumped MATCHES "^[0-9.]+$")
    set(V_GCC "${dumped}")
  endif()
endif()

# ---- The bill
set(components "")
# (Entries joined by hand, not as a CMake list: descriptions may have semicolons. The new entry is in the variable entry.)
set(comma ",\n")
# name version licence(SPDX expression) purl products(client;server) description
function(component name version license purl products description)
  if(NOT products MATCHES "${PRODUCT}")
    return()
  endif()
  string(REPLACE "\"" "\\\"" description "${description}")
  string(MAKE_C_IDENTIFIER "${name}" ref)
  set(purl_json "")
  if(NOT purl STREQUAL "")
    # "{V}" is the version; a purl names none when it is not known.
    if(version MATCHES "^[0-9]")
      string(REPLACE "{V}" "${version}" purl "${purl}")
    else()
      string(REGEX REPLACE "@v?{V}$" "" purl "${purl}")
    endif()
    set(purl_json ",\n      \"purl\": \"${purl}\"")
  endif()
  set(entry "    {\n      \"type\": \"library\",\n      \"bom-ref\": \"${ref}\",\n      \"name\": \"${name}\",\n      \"version\": \"${version}\",\n      \"description\": \"${description}\",\n      \"licenses\": [{\"expression\": \"${license}\"}]${purl_json}\n    }")
  if(components STREQUAL "")
    set(components "${entry}" PARENT_SCOPE)
  else()
    set(components "${components}${comma}${entry}" PARENT_SCOPE)
  endif()
endfunction()

component("enet" "${V_ENET}" "MIT" "pkg:github/lsalzman/enet@v{V}" "client;server"
          "Networking (UDP). Built in; modified for Hiili (several hosts on one port).")
component("nlohmann-json" "${V_JSON}" "MIT" "pkg:github/nlohmann/json@v{V}" "client;server"
          "JSON for Modern C++. Built in (header only, bundled with tinygltf).")
component("stb_image" "${V_STB}" "MIT OR Unlicense" "pkg:github/nothings/stb" "client;server"
          "Image decoding. Built in (header only).")
component("glm" "${V_GLM}" "MIT" "pkg:github/g-truc/glm@{V}" "client;server"
          "Mathematics. Built in (header only).")
component("secp256k1" "${V_SECP}" "MIT" "pkg:github/bitcoin-core/secp256k1@v{V}" "client;server"
          "Schnorr signatures: the client's KAS wallet signs, the server verifies land parcel payments. Built in.")
component("blake3" "${V_BLAKE3}" "CC0-1.0 OR Apache-2.0" "pkg:github/BLAKE3-team/BLAKE3@{V}" "client;server"
          "Hashing for Kaspa addresses and transactions. Built in (portable C).")
component("argon2" "${V_ARGON2}" "CC0-1.0 OR Apache-2.0" "pkg:github/P-H-C/phc-winner-argon2@{V}" "client;server"
          "Argon2id key derivation: the wallet file's encryption key. Built in.")
component("monocypher" "${V_MONO}" "BSD-2-Clause OR CC0-1.0" "pkg:github/LoupVaillant/Monocypher" "client;server"
          "XChaCha20-Poly1305 and X25519: the wallet file's encryption and the sealed login. Built in.")
component("kaswallet-derived" "unversioned" "ISC" "" "client;server"
          "Wallet logic adapted from kaswallet (Hoosat Oy, kaspanet, btcsuite, Decred developers). Built in.")
component("tinygltf" "${V_GLTF}" "MIT" "pkg:github/syoyo/tinygltf@v{V}" "client"
          "glTF model loading. Built in (header only).")
component("tinyobjloader" "${V_TOBJ}" "MIT" "pkg:github/tinyobjloader/tinyobjloader" "client"
          "OBJ model loading. Built in (header only).")
component("bip39-english-wordlist" "1" "MIT" "pkg:github/bitcoin/bips" "client"
          "The BIP-39 English word list of the wallet's recovery phrase.")
component("glfw" "${V_GLFW}" "Zlib" "pkg:github/glfw/glfw@{V}" "client"
          "Window and input. Linked statically on Windows; libglfw.so.3 in lib/ on Linux.")
component("vulkan-loader" "system" "Apache-2.0" "pkg:github/KhronosGroup/Vulkan-Loader" "client"
          "Vulkan loader, linked dynamically. From the graphics driver; the Windows package also brings vulkan-1.dll.")
component("gcc-runtime" "${V_GCC}" "GPL-3.0-or-later WITH GCC-exception-3.1" "pkg:generic/gcc@{V}" "client;server"
          "libstdc++ and libgcc, linked statically (MinGW-w64 on Windows).")

# Files the package brings besides the program: their hashes.
if(DEFINED PACKAGE_DIR AND EXISTS "${PACKAGE_DIR}")
  get_filename_component(PACKAGE_DIR "${PACKAGE_DIR}" ABSOLUTE)
  file(GLOB bundled RELATIVE "${PACKAGE_DIR}" "${PACKAGE_DIR}/*.dll" "${PACKAGE_DIR}/lib/*.so*")
  list(SORT bundled)
  foreach(path ${bundled})
    file(SHA256 "${PACKAGE_DIR}/${path}" sha)
    string(MAKE_C_IDENTIFIER "file-${path}" ref)
    set(components "${components}${comma}    {\n      \"type\": \"file\",\n      \"bom-ref\": \"${ref}\",\n      \"name\": \"${path}\",\n      \"description\": \"Shared library shipped in the package.\",\n      \"hashes\": [{\"alg\": \"SHA-256\", \"content\": \"${sha}\"}]\n    }")
  endforeach()
endif()

set(refs "")
string(REGEX MATCHALL "\"bom-ref\": \"[^\"]+\"" found "${components}")
foreach(match ${found})
  string(REGEX REPLACE "\"bom-ref\": " "" ref "${match}")
  set(refs "${refs}${ref}, ")
endforeach()
string(REGEX REPLACE ", $" "" refs "${refs}")

file(SHA256 "${EXE}" exe_sha)
get_filename_component(exe_name "${EXE}" NAME)
string(TIMESTAMP now "%Y-%m-%dT%H:%M:%SZ" UTC)
string(UUID serial NAMESPACE "6ba7b811-9dad-11d1-80b4-00c04fd430c8" NAME "hiili-${PRODUCT}-${VERSION}-${exe_sha}" TYPE SHA1)
if(PRODUCT STREQUAL "client")
  set(product_name "Hiili")
else()
  set(product_name "Hiili Server")
endif()

file(WRITE "${OUT}" "{
  \"bomFormat\": \"CycloneDX\",
  \"specVersion\": \"1.6\",
  \"serialNumber\": \"urn:uuid:${serial}\",
  \"version\": 1,
  \"metadata\": {
    \"timestamp\": \"${now}\",
    \"lifecycles\": [{\"phase\": \"build\"}],
    \"tools\": {\"components\": [{\"type\": \"application\", \"name\": \"tools/sbom.cmake\"}]},
    \"manufacturer\": {\"name\": \"Toni Lukkaroinen\"},
    \"component\": {
      \"type\": \"application\",
      \"bom-ref\": \"hiili-${PRODUCT}\",
      \"name\": \"${product_name}\",
      \"version\": \"${VERSION}\",
      \"description\": \"${exe_name}\",
      \"hashes\": [{\"alg\": \"SHA-256\", \"content\": \"${exe_sha}\"}],
      \"licenses\": [{\"license\": {\"name\": \"Proprietary\"}}],
      \"externalReferences\": [
        {\"type\": \"distribution\", \"url\": \"https://tomulo.itch.io/hiili\"},
        {\"type\": \"security-contact\", \"url\": \"https://hiili.hoosat.fi/security/\"}
      ]
    }
  },
  \"components\": [
${components}
  ],
  \"dependencies\": [
    {\"ref\": \"hiili-${PRODUCT}\", \"dependsOn\": [${refs}]}
  ]
}
")
message(STATUS "SBOM: ${OUT}")
