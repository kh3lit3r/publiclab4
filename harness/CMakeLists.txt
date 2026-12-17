cmake_minimum_required(VERSION 3.22)

project(hamarc_harness LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Путь к лабе. По умолчанию — каталог выше, потому что harness/ лежит внутри
# репозитория лабы. Корневой CMakeLists.txt лабы намеренно не подключается:
# вместе с ним подтянулись бы её собственные тесты.
set(HAMARC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "Path to the labwork4 repository")
get_filename_component(HAMARC_DIR_ABS "${HAMARC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
foreach(required lib/hamming.cpp lib/hamming_stream.cpp lib/archiver.cpp bin/main.cpp)
  if(NOT EXISTS "${HAMARC_DIR_ABS}/${required}")
    message(FATAL_ERROR "Не нашёл ${required} в HAMARC_DIR=${HAMARC_DIR_ABS}")
  endif()
endforeach()

set(LAB_LIB "${HAMARC_DIR_ABS}/lib")

# По одной библиотеке на файл лабы. Программа слоя L0 подключает файл лабы
# директивой #include, поэтому линковать её с библиотекой, содержащей тот же
# файл, нельзя — будут дублирующиеся символы. Отдельные библиотеки позволяют
# подключить ровно те файлы, от которых зависит подключённый.
add_library(lab_hamming STATIC "${LAB_LIB}/hamming.cpp")
target_include_directories(lab_hamming PUBLIC "${LAB_LIB}")

add_library(lab_stream STATIC "${LAB_LIB}/hamming_stream.cpp")
target_link_libraries(lab_stream PUBLIC lab_hamming)

add_library(lab_archiver STATIC "${LAB_LIB}/archiver.cpp")
target_link_libraries(lab_archiver PUBLIC lab_stream)

# Бинарник собирается описанием самой лабы: так слой CLI проверяет ровно то,
# что получит преподаватель. В bin/CMakeLists.txt каталог заголовков задан через
# CMAKE_SOURCE_DIR, а он здесь указывает на harness/, поэтому правильный путь
# дописывается рядом; файл лабы при этом не меняется.
add_subdirectory("${HAMARC_DIR_ABS}/bin" lab_bin)
target_include_directories(hamarc PRIVATE "${LAB_LIB}")

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/releases/download/v1.16.0/googletest-1.16.0.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP ON
  FIND_PACKAGE_ARGS NAMES GTest
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(HARNESS_SHARED src/test_main.cpp src/support.cpp src/reference.cpp)

# Слои L1-L4: лаба линкуется как библиотека, тесты говорят с публичным API.
add_executable(
  hamarc_unit
  ${HARNESS_SHARED}
  src/l1_codec_test.cpp
  src/l2_stream_test.cpp
  src/l3_format_test.cpp
  src/l4_operations_test.cpp
)
target_include_directories(hamarc_unit PRIVATE src)
target_link_libraries(hamarc_unit PRIVATE GTest::gtest lab_archiver)

# Слой L5: запуск собранного бинарника лабы как отдельного процесса.
add_executable(hamarc_cli ${HARNESS_SHARED} src/l5_cli_test.cpp)
target_include_directories(hamarc_cli PRIVATE src)
target_link_libraries(hamarc_cli PRIVATE GTest::gtest)
target_compile_definitions(hamarc_cli PRIVATE HAMARC_EXE="$<TARGET_FILE:hamarc>")
add_dependencies(hamarc_cli hamarc)

# Слой L0: тесты внутренних функций по одной. Файл лабы подключается прямо в
# тестовую единицу трансляции, поэтому видны и анонимное пространство имён, и
# приватные методы классов. На каждый файл лабы — своя программа: одноимённые
# помощники из разных файлов в одной единице трансляции столкнулись бы.
function(add_probe name probe_source)
  add_executable(${name} src/${probe_source} ${HARNESS_SHARED})
  target_include_directories(${name} PRIVATE src "${LAB_LIB}" "${HAMARC_DIR_ABS}/bin")
  target_link_libraries(${name} PRIVATE GTest::gtest ${ARGN})
endfunction()

add_probe(probe_hamming p_hamming.cpp)
add_probe(probe_stream p_hamming_stream.cpp lab_hamming)
add_probe(probe_archiver p_archiver.cpp lab_stream)
add_probe(probe_main p_main.cpp lab_archiver)

enable_testing()
include(GoogleTest)
# PRE_TEST: список тестов собирается в момент ctest, а не на сборке.
# Порядок вызовов задаёт порядок тестов в ctest: сначала отдельные функции
# (слой L0), потом сборка из них. С --stop-on-failure это и есть
# «остановиться на самом нижнем сломанном уровне».
gtest_discover_tests(probe_hamming DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "L0;hamming")
gtest_discover_tests(probe_stream DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "L0;stream")
gtest_discover_tests(probe_archiver DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "L0;archiver")
gtest_discover_tests(probe_main DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "L0;main")
gtest_discover_tests(hamarc_unit DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "unit")
gtest_discover_tests(hamarc_cli DISCOVERY_MODE PRE_TEST
                     PROPERTIES TIMEOUT 900 LABELS "cli")
