add_library(
	content
	STATIC
	include/content/file.h
	include/content/mounts.h
	include/content/pfs.h
	include/content/pkg.h
	include/content/title.h
	include/content/tree.h
	include/content/zip.h
	src/file.cpp
	src/inflate.cpp
	src/inflate.h
	src/mounts.cpp
	src/pfs.cpp
	src/pkg.cpp
	src/title.cpp
	src/tree.cpp
	src/zip.cpp
)

target_include_directories(content PUBLIC include)
target_link_libraries(content PRIVATE crypto miniz psvpfsparser)
