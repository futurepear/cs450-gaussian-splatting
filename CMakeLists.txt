cmake_minimum_required(VERSION 3.10 FATAL_ERROR)

project(gaussiansplatting)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(cmake/genrsrc.cmake)

find_package(OpenGL REQUIRED)

set(GLFW_BUILD_DOCS OFF)
set(GLFW_INSTALL OFF)
add_subdirectory(glfw-3.5.1)

add_subdirectory(glm)

set(SRC "src")
add_executable(gaussiansplatting
	${SRC}/camera.cpp ${SRC}/camera.h
	${SRC}/edge.cpp ${SRC}/edge.h
	${SRC}/main.cpp
	${SRC}/mesh.cpp ${SRC}/mesh.h
	${SRC}/ply.c ${SRC}/ply.h
	${SRC}/shader.cpp ${SRC}/shader.h	
	${SRC}/stb_image.c ${SRC}/stb_image.h
	${SRC}/triangle.cpp ${SRC}/triangle.h
	${SRC}/vertex.cpp ${SRC}/vertex.h

	glad/src/gl.c
)

# Add any other resources you want to your program here
set(RESOURCES
	"shaders/splat.vert"
	"shaders/splat.frag"
)

AddResources(gaussiansplatting ${CMAKE_CURRENT_SOURCE_DIR} ${RESOURCES})

target_link_libraries(gaussiansplatting glfw glm OpenGL::GL)
target_include_directories(gaussiansplatting PRIVATE glad/include)
