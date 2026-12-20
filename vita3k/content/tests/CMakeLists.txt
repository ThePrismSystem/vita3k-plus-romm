# The content module doesn't use the rest of Vita3K, so its tests also build on their own:
#   cmake -S vita3k/content/tests -B build-content && cmake --build build-content && build-content/content-tests
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	cmake_minimum_required(VERSION 3.22)
	project(content-tests LANGUAGES C CXX)
	set(CMAKE_CXX_STANDARD 23)
	if(NOT CMAKE_BUILD_TYPE)
		set(CMAKE_BUILD_TYPE RelWithDebInfo)
	endif()

	set(EXTERNAL ${CMAKE_CURRENT_SOURCE_DIR}/../../../external)
	find_package(Threads REQUIRED)
	find_package(OpenSSL REQUIRED)
	add_library(crypto INTERFACE)
	target_link_libraries(crypto INTERFACE OpenSSL::Crypto)
	add_library(miniz STATIC ${EXTERNAL}/miniz/miniz.c)
	target_include_directories(miniz PUBLIC ${EXTERNAL}/miniz)
	add_library(googletest STATIC
		${EXTERNAL}/googletest/googletest/src/gtest_main.cc
		${EXTERNAL}/googletest/googletest/src/gtest-all.cc)
	target_include_directories(googletest PUBLIC ${EXTERNAL}/googletest/googletest/include PRIVATE ${EXTERNAL}/googletest/googletest)
	target_link_libraries(googletest PUBLIC Threads::Threads)
	add_subdirectory(${EXTERNAL}/psvpfstools psvpfstools)
	add_subdirectory(.. content)
endif()

add_executable(
	content-tests
	mounts_tests.cpp
	pfs_tests.cpp
	pfs_writer.cpp
	pfs_writer.h
	pkg_tests.cpp
	pkg_writer.cpp
	pkg_writer.h
	test_files.cpp
	test_files.h
	title_tests.cpp
	tree_tests.cpp
	zip_tests.cpp
)

target_link_libraries(content-tests PRIVATE content crypto googletest miniz psvpfsparser)
