add_executable(
    hamarc
    main.cpp
    ../lib/hamming.cpp
    ../lib/hamming_stream.cpp
    ../lib/archiver.cpp
)

target_include_directories(hamarc PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_compile_features(hamarc PRIVATE cxx_std_23)