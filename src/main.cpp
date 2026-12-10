#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "mesh.h"
#include "vertex.h"
#include "edge.h"
#include "triangle.h"
#include "camera.h"
#include "shader.h"

#include <gaussiansplatting_resources.h>
#include "stb_image.h"

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "read_splat.hpp"
#include "gaussian.hpp"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <cassert>
#include <cstdint>
#include <cmath>
#include <algorithm>

#include <filesystem>
#include <iostream>

static GLFWwindow *window;
static bool use_GL21 = false;
static bool needs_repaint = false;

static Camera camera;

static glm::vec2 mouse_pos;

static ShaderProgram *gaussian_shader = nullptr;
static GLuint ssbo;
GLuint vao;

static std::vector<Gaussian> gaussians;        // original (unsorted) order
static std::vector<Gaussian> sorted_gaussians; // back-to-front order uploaded to the SSBO
static std::vector<float> sort_depths;
static std::vector<uint32_t> sort_keys;
static std::vector<uint32_t> sort_counts;
static glm::mat4 last_sort_view(0.0f);
static bool sort_valid = false;

static double last_frame_time;
static double repaint_timeout;

// FPS stats (reset each time F is pressed)
static uint64_t stats_frames = 0;
static double stats_start_time = 0.0;
static double stats_render_time = 0.0; // total seconds spent inside display()

struct TrackballDragPlaneInfo
{
	bool enabled;
	glm::vec3 target;
	glm::vec3 right, up;
	glm::vec2 mouse_down_pos;
};

static TrackballDragPlaneInfo drag_plane_info = {
	false,
	glm::vec3(0.0f),
	glm::vec3(0.0f), glm::vec3(0.0f),
	glm::vec2(0.0f)
};


static void create_window_and_context();
static void load_shaders();

static void display();
static void repaint();
static void sort_and_upload_gaussians(const glm::mat4 &view);
static void setup_lighting();

static bool movement_key_held();
static void update_movement(float dt);

static void on_resize(GLFWwindow *window, int width, int height);
static void on_key(GLFWwindow *window, int key, int scancode, int action, int mods);
static void on_mouse_button(GLFWwindow *window, int button, int action, int mods);
static void on_mouse_motion(GLFWwindow *window, double xpos, double ypos);
static void on_scroll(GLFWwindow *window, double xoffset, double yoffset);

static void print_fps_stats();

static void display_help()
{
	printf("Usage: gaussian-splatting [options] <scene.ply>\n"
	       "Options:\n"
	       "  -h, --help    Show this help\n");
}

int main(int argc, char *argv[])
{
	const char *path_to_load = nullptr;
	for (int i = 1; i < argc; ++i)
	{
		char *arg = argv[i];
		if (!strcmp(arg, "--help") || !strcmp(arg, "-h"))
		{
			display_help();
			return 0;
		}
		else if (i == argc - 1)
			path_to_load = arg;
		else
		{
			printf("Unknown switch `%s'\n", arg);
			return 1;
		}
	}

	if (!path_to_load)
	{
		display_help();
		return 1;
	}

	if (!glfwInit())
	{
		printf("glfwInit failed\n");
		return 1;
	}

	create_window_and_context();
	load_shaders();

	glfwSetWindowSizeCallback(window, on_resize);
	glfwSetKeyCallback(window, on_key);
	glfwSetMouseButtonCallback(window, on_mouse_button);
	glfwSetCursorPosCallback(window, on_mouse_motion);
	glfwSetScrollCallback(window, on_scroll);


	std::vector<RawGaussian> rawGaussians = readGaussianSplatPLY(path_to_load);

    printf("Loaded %zu gaussians\n", rawGaussians.size());

    
    gaussians.reserve(rawGaussians.size());

    for (const RawGaussian& raw : rawGaussians) {
        gaussians.push_back(convertGaussian(raw));
    }
    
    glGenBuffers(1, &ssbo);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);

	//create global vao cuz zmore efficient to do it once
	glGenVertexArrays(1, &vao);

    glBufferData(
        GL_SHADER_STORAGE_BUFFER,
        gaussians.size() * sizeof(Gaussian),
        gaussians.data(),
        GL_DYNAMIC_DRAW
    );

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);


	camera.reset();

	int width, height;
	glfwGetFramebufferSize(window, &width, &height);
	camera.set_size(width, height);

	glfwShowWindow(window);

	GLFWmonitor *monitor = glfwGetWindowMonitor(window);
	if (!monitor)
		monitor = glfwGetPrimaryMonitor();

	if (monitor)
	{
		const GLFWvidmode *mode = glfwGetVideoMode(monitor);
		repaint_timeout = 1.0 / mode->refreshRate;
	}
	else
		repaint_timeout = 1.0 / 60.0;

	stats_start_time = glfwGetTime();
	display();
	double last_move_time = glfwGetTime();
	while (!glfwWindowShouldClose(window))
	{
		bool was_moving = movement_key_held();
		if (was_moving)
			glfwPollEvents();
		else
			glfwWaitEvents();

		double now = glfwGetTime();
		float dt = was_moving ? static_cast<float>(now - last_move_time) : 0.0f;
		if (dt > 0.1f)
			dt = 0.1f; // safety clamp, e.g. if the window was being dragged
		last_move_time = now;
		update_movement(dt);

		if (needs_repaint)
			display();
	}

	// delete mesh;
	glfwTerminate();
	return 0;
}


static void create_window_and_context()
{
	glfwWindowHint(GLFW_DEPTH_BITS, 24);
	glfwWindowHint(GLFW_STENCIL_BITS, 8);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_COMPAT_PROFILE);

	printf("Creating window with OpenGL 3.2 compatability context...");
	window = glfwCreateWindow(640, 480, "gaussian-splatting-renderer", nullptr, nullptr);
	if (!window)
	{
		printf(" Failed.\nTrying 2.1 context...");
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_ANY_PROFILE);
		window = glfwCreateWindow(640, 480, "gaussian-splatting-renderer", nullptr, nullptr);
		if (!window)
		{
			const char *desc;
			glfwGetError(&desc);
			printf(" Failed (%s).\n", desc);
			exit(1);
		}
		printf(" OK.\n");

		glfwMakeContextCurrent(window);
		if (!gladLoadGL(glfwGetProcAddress)) {
            throw std::runtime_error("Failed to initialize GLAD");
        }

		printf("Checking for GL_EXT_geometry_shader4...");

		const char *ext = (const char *)glGetString(GL_EXTENSIONS);	
		bool has_gs = ext && strstr(ext, "GL_EXT_geometry_shader4");
		if (!has_gs)
		{
			printf(" Failed.\n");
			exit(1);
		}

		printf(" OK.\n");

		use_GL21 = true;
	}
	else
	{
		printf(" OK.\n");

		glfwMakeContextCurrent(window);
		gladLoadGL((GLADloadfunc)glfwGetProcAddress);

		use_GL21 = false;
	}

	glfwSwapInterval(1);

	printf("OpenGL Vendor: %s\n", glGetString(GL_VENDOR));
	printf("OpenGL Renderer: %s\n", glGetString(GL_RENDERER));
	printf("OpenGL Version: %s\n", glGetString(GL_VERSION));
	printf("GLSL Version: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));
}

static void load_shaders()
{
	gaussian_shader = new ShaderProgram();
	gaussian_shader->compile_and_attach(GL_VERTEX_SHADER, "shaders/splat.vert");
	gaussian_shader->compile_and_attach(GL_FRAGMENT_SHADER, "shaders/splat.frag");
	gaussian_shader->link();
}



static void display()
{
	last_frame_time = glfwGetTime();
	needs_repaint = false;
	glViewport(0, 0, camera.width(), camera.height());

	glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glEnable(GL_PROGRAM_POINT_SIZE);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);


	const glm::mat4 &projection = camera.projection();
	const glm::mat4 &view = camera.view();
	// glm::mat4 modelview = view * mesh->model;

	// re-sort back-to-front whenever the camera moved/rotated since the last sort
	if (!sort_valid || view != last_sort_view)
	{
		sort_and_upload_gaussians(view);
		last_sort_view = view;
		sort_valid = true;
	}

	gaussian_shader->use();

	//set uniforms
	glUniformMatrix4fv(glGetUniformLocation(gaussian_shader->id(), "view"), 1, GL_FALSE, glm::value_ptr(view));
	glUniformMatrix4fv(glGetUniformLocation(gaussian_shader->id(), "projection"), 1, GL_FALSE, glm::value_ptr(projection));

	glUniform2f(glGetUniformLocation(gaussian_shader->id(), "screenSize"), (GLfloat)camera.width(), (GLfloat)camera.height());


	glBindVertexArray(vao);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);
	glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, gaussians.size());

	glfwSwapBuffers(window);

	++stats_frames;
	stats_render_time += glfwGetTime() - last_frame_time;
}

static void print_fps_stats()
{
	double elapsed = glfwGetTime() - stats_start_time;
	double avg_fps = elapsed > 0.0 ? stats_frames / elapsed : 0.0;
	double avg_frame_ms = stats_frames > 0 ? stats_render_time / stats_frames * 1000.0 : 0.0;
	double render_fps = stats_render_time > 0.0 ? stats_frames / stats_render_time : 0.0;

	printf("[FPS] %llu frames in %.2f s -> avg %.2f FPS | avg frame time %.3f ms (%.2f FPS while rendering)\n",
	       (unsigned long long)stats_frames, elapsed, avg_fps, avg_frame_ms, render_fps);
	fflush(stdout);

	stats_frames = 0;
	stats_render_time = 0.0;
	stats_start_time = glfwGetTime();
}

// sorts gaussians back-to-front by view-space depth and re-uploads the SSBO.
static void sort_and_upload_gaussians(const glm::mat4 &view)
{
	const size_t n = gaussians.size();
	if (n == 0)
		return;

	const glm::vec4 zrow(view[0][2], view[1][2], view[2][2], view[3][2]);

	sort_depths.resize(n);
	float min_z = INFINITY, max_z = -INFINITY;
	for (size_t i = 0; i < n; ++i)
	{
		const glm::vec4 &p = gaussians[i].position;
		float z = zrow.x * p.x + zrow.y * p.y + zrow.z * p.z + zrow.w;
		sort_depths[i] = z;
		min_z = std::min(min_z, z);
		max_z = std::max(max_z, z);
	}

	const uint32_t BUCKETS = 1u << 16;
	const float range = max_z - min_z;
	const float scale = range > 0.0f ? (float)(BUCKETS - 1) / range : 0.0f;

	sort_keys.resize(n);
	sort_counts.assign(BUCKETS, 0);
	for (size_t i = 0; i < n; ++i)
	{
		uint32_t k = (uint32_t)((sort_depths[i] - min_z) * scale);
		if (k >= BUCKETS) k = BUCKETS - 1;
		sort_keys[i] = k;
		++sort_counts[k];
	}

	uint32_t total = 0;
	for (uint32_t b = 0; b < BUCKETS; ++b)
	{
		uint32_t c = sort_counts[b];
		sort_counts[b] = total;
		total += c;
	}

	sorted_gaussians.resize(n);
	for (size_t i = 0; i < n; ++i)
		sorted_gaussians[sort_counts[sort_keys[i]]++] = gaussians[i];

	glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
	glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Gaussian), sorted_gaussians.data());
}

static void repaint()
{
	needs_repaint = true;

	// display immediately if been too long
	double time = glfwGetTime();
	double dt = time = last_frame_time;
	if (dt >= repaint_timeout)
		display();
}

static bool movement_key_held()
{
	return glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS ||
	       glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS ||
	       glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS ||
	       glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS;
}

static void update_movement(float dt)
{
	glm::vec3 dir(0.0f);
	if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir += camera.front();
	if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir -= camera.front();
	if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir += camera.right();
	if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir -= camera.right();

	if (glm::dot(dir, dir) < 1e-8f)
		return;

	const float speed = 1.0f * camera.target_distance();
	camera.set_target(camera.target() + glm::normalize(dir) * speed * dt);
	needs_repaint = true;
}

static void on_resize(GLFWwindow *window, int width, int height)
{
	int w, h;
	glfwGetFramebufferSize(window, &w, &h);
	
	camera.set_size(w, h);
	repaint();
}

static void on_key(GLFWwindow *window, int key, int scancode, int action, int mods)
{
	switch (key)
	{
	default:
		break;
	case GLFW_KEY_ESCAPE:
		if (action == GLFW_PRESS)
			glfwSetWindowShouldClose(window, 1);
		break;
	case GLFW_KEY_F:
		if (action == GLFW_PRESS)
			print_fps_stats();
		break;
	case GLFW_KEY_R:
		if (action == GLFW_PRESS)
		{
			camera.reset();
			repaint();
		}
		break;
	}
}

static void on_mouse_button(GLFWwindow *window, int button, int action, int mods)
{
	if (button == GLFW_MOUSE_BUTTON_1)
	{
		if (action == GLFW_PRESS)
		{
			if (mods & GLFW_MOD_CONTROL)
			{
				drag_plane_info.enabled = true;
				drag_plane_info.target = camera.target();
				drag_plane_info.right = camera.right();
				drag_plane_info.up = camera.up();
				drag_plane_info.mouse_down_pos = mouse_pos;
			}
			else if (mods & GLFW_MOD_SHIFT)
			{
				
			}
		}
		else if (action == GLFW_RELEASE)
		{
			if (drag_plane_info.enabled)
				drag_plane_info.enabled = false;
		}
	}
}

static void on_mouse_motion(GLFWwindow *window, double xpos, double ypos)
{
	const glm::vec2 new_pos(static_cast<float>(xpos), static_cast<float>(ypos));
	const glm::vec2 old_pos = mouse_pos;
	mouse_pos = new_pos;


	if (drag_plane_info.enabled)
	{
		glm::vec2 delta = mouse_pos - drag_plane_info.mouse_down_pos;
		glm::vec2 local = delta / glm::vec2(-camera.width(), camera.height());
		local *= camera.target_distance();
		glm::vec3 world = drag_plane_info.right*local.x + drag_plane_info.up*local.y;
		camera.set_target(drag_plane_info.target + world);
		repaint();
	}
	else
	{
		if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_1) == GLFW_PRESS)
		{
			camera.trackball(old_pos, new_pos);
			repaint();
		}
	}
}

static void on_scroll(GLFWwindow *window, double xoffset, double yoffset)
{
	if (!std::isnormal(yoffset))
		return;

	float d = camera.target_distance();
	if (yoffset > 0.0)
		d /= 1.125f;
	else
		d *= 1.125f;
	camera.set_target_distance(d);

	repaint();
}
