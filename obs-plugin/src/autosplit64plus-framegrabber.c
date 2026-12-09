/**
 * OBS Plugin for AutoSplit64+
 * This plugin captures video frames from OBS and shares them through shared memory
 * for Autosplit64+ to consume.
 */

#include <obs-module.h>
#include <graphics/vec4.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#endif
#include "constants.h"

OBS_DECLARE_MODULE()

/**
 * Filter data structure that holds the state of our video capture filter
 */
struct filter_data {
	obs_source_t *context;   // OBS source context
	gs_texrender_t *render;  // Graphics render target
	gs_stagesurf_t *staging; // Staging surface for CPU access
	uint32_t width;          // Current frame width
	uint32_t height;         // Current frame height
	uint8_t *image_data;     // Buffer for BGR pixel data
#ifdef _WIN32
	HANDLE shmem;            // Windows shared memory handle
#else
	int shmem_fd;            // POSIX shared memory file descriptor (-1 when closed)
	size_t shmem_size;       // Size of the current mapping (16-byte header + pixels)
#endif
	uint8_t *pBuf;           // Pointer to the mapped view of the shared memory
	uint32_t frame_counter;  // Frame counter for synchronization
	bool shmem_valid;        // Track if shared memory is valid
	bool is_valid;           // Track if this is a valid instance
};

static bool filter_instance_exists = false;

/**
 * Returns the display name of the filter
 *
 * @param unused Unused parameter
 * @return The display name of the filter
 */
static const char *filter_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "AS64+ Frame grabber";
}

/**
 * Creates a new instance of the filter
 * Initializes rendering resources and shared memory
 *
 * @param settings OBS data settings
 * @param source OBS source
 * @return Pointer to the created filter data
 */
static void *filter_create(obs_data_t *settings, obs_source_t *source)
{
	UNUSED_PARAMETER(settings);
	struct filter_data *filter = bzalloc(sizeof(struct filter_data));
	if (!filter) {
		blog(LOG_ERROR, "Failed to allocate filter data");
		return NULL;
	}

	filter->context = source;
	filter->is_valid = !filter_instance_exists;
	
	if (!filter->is_valid) {
		blog(LOG_WARNING, "AS64+ Frame grabber: Only one instance allowed");
		return filter; // Return filter anyway so properties can show error
	}

	filter_instance_exists = true;
	filter->render = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	if (!filter->render) {
		blog(LOG_ERROR, "Failed to create texture renderer");
		bfree(filter);
		return NULL;
	}

	filter->frame_counter = 0;
	filter->shmem_valid = false;
#ifndef _WIN32
	// bzalloc zeroed the struct, but 0 is a valid fd (stdin); use -1 for "none".
	filter->shmem_fd = -1;
#endif

	return filter;
}

/**
 * Creates the properties for the filter
 *
 * @param data Pointer to the filter data
 * @return Pointer to the created properties
 */
#ifdef _WIN32
#define AS64_OPEN_URL(url) do { if (system("start " url)) { } } while (0)
#else
// "start" is a Windows shell builtin; on Linux open the default browser.
#define AS64_OPEN_URL(url) do { if (system("xdg-open '" url "' >/dev/null 2>&1 &")) { } } while (0)
#endif

static bool github_button_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	AS64_OPEN_URL(GITHUB_URL);
	return false;
}

static bool discord_button_clicked(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	UNUSED_PARAMETER(data);
	AS64_OPEN_URL(DISCORD_URL);
	return false;
}

static obs_properties_t *filter_properties(void *data)
{
	struct filter_data *filter = data;
	obs_properties_t *props = obs_properties_create();

	if (!filter || !filter->is_valid) {
		obs_properties_add_text(
			props,
			"error_message",
			"❌ Error: Only one AS64+ Frame Grabber instance allowed",
			OBS_TEXT_INFO);
		return props;
	}

	// Info group
	obs_properties_add_text(props, "plugin_description", "AutoSplit64+ Frame Grabber", OBS_TEXT_INFO);
	obs_properties_add_text(props, "description",
				"This plugin captures frames from the video source and shares them with "
				"AutoSplit64+.\nAdd this filter to any video source "
				"you want AutoSplit64+ to analyze.",
				OBS_TEXT_INFO);

	// Social links - directly in props instead of a group for horizontal layout.
	// add_button2 (vs the deprecated add_button) matches the 3-arg click
	// callback signature these handlers already use; priv data is unused (NULL).
	obs_properties_add_button2(props, "github_link", "📂 GitHub Repository", github_button_clicked, NULL);
	obs_properties_add_button2(props, "discord_link", "💬 Join Discord", discord_button_clicked, NULL);

	// Version and author info - directly use the constants
	obs_properties_add_text(props, "version", PLUGIN_VERSION, OBS_TEXT_INFO);
	obs_properties_add_text(props, "author", PLUGIN_AUTHOR, OBS_TEXT_INFO);

	return props;
}

/**
 * Opens shared memory for the given dimensions.
 *
 * @param filter Pointer to the filter data
 * @param width Frame width
 * @param height Frame height
 * @return True if shared memory was successfully opened, false otherwise
 */
static bool open_shmem(struct filter_data *filter, uint32_t width, uint32_t height)
{
	if (filter->shmem_valid && filter->pBuf) {
		// Already open, no need to recreate
		return true;
	}

	const size_t size = 16 + (size_t)width * height * 4;

#ifdef _WIN32
	filter->shmem = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)size, AS64_SHMEM_NAME);
	if (filter->shmem) {
		filter->pBuf = MapViewOfFile(filter->shmem, FILE_MAP_ALL_ACCESS, 0, 0, size);
		if (filter->pBuf) {
			filter->shmem_valid = true;
			blog(LOG_INFO, "Opened shared memory connection");
			return true;
		} else {
			blog(LOG_ERROR, "Failed to map shared memory: %lu", GetLastError());
			CloseHandle(filter->shmem);
			filter->shmem = NULL;
		}
	} else {
		blog(LOG_ERROR, "Failed to create shared memory");
	}
	return false;
#else
	// Create (or reopen) the POSIX segment. Unlink any stale segment first so a
	// previous crash can't leave us attached to an orphaned, wrong-sized object.
	shm_unlink(AS64_SHMEM_NAME);

	int fd = shm_open(AS64_SHMEM_NAME, O_CREAT | O_RDWR, 0666);
	if (fd == -1) {
		blog(LOG_ERROR, "Failed to create shared memory '%s': %s", AS64_SHMEM_NAME, strerror(errno));
		return false;
	}

	if (ftruncate(fd, (off_t)size) == -1) {
		blog(LOG_ERROR, "Failed to size shared memory: %s", strerror(errno));
		close(fd);
		shm_unlink(AS64_SHMEM_NAME);
		return false;
	}

	void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) {
		blog(LOG_ERROR, "Failed to map shared memory: %s", strerror(errno));
		close(fd);
		shm_unlink(AS64_SHMEM_NAME);
		return false;
	}

	filter->shmem_fd = fd;
	filter->pBuf = (uint8_t *)p;
	filter->shmem_size = size;
	filter->shmem_valid = true;
	blog(LOG_INFO, "Opened shared memory connection (%zu bytes)", size);
	return true;
#endif
}

static bool close_shmem(struct filter_data *filter)
{
	if (filter->pBuf) {
		// Signal to readers that we're closing by setting dimensions to -1
		uint32_t *header = (uint32_t *)filter->pBuf;
		header[0] = 0xFFFFFFFFu;
		header[1] = 0xFFFFFFFFu;
		header[2] = 0xFFFFFFFFu;
		header[3] = 0;

#ifdef _WIN32
		FlushViewOfFile(filter->pBuf, 16);
		UnmapViewOfFile(filter->pBuf);
#else
		msync(filter->pBuf, 16, MS_SYNC);
		munmap(filter->pBuf, filter->shmem_size);
#endif
		filter->pBuf = NULL;
	}

#ifdef _WIN32
	if (filter->shmem) {
		if (CloseHandle(filter->shmem)) {
			blog(LOG_INFO, "Closed the shared memory");
		} else {
			blog(LOG_ERROR, "Failed to close the shared memory: %lu", GetLastError());
		}
		filter->shmem = NULL;
	}
#else
	if (filter->shmem_fd != -1) {
		close(filter->shmem_fd);
		filter->shmem_fd = -1;
	}
	// Remove the name from /dev/shm so no stale segment is left behind. This is
	// the fix for the known Linux-fork bug where the segment lingered after the
	// filter was removed and broke the next init.
	shm_unlink(AS64_SHMEM_NAME);
	filter->shmem_size = 0;
	blog(LOG_INFO, "Closed the shared memory");
#endif

	filter->shmem_valid = false;
	return true;
}

/**
 * Copys the data to the shared memory.
 *
 * @param filter Pointer to the filter data
 * @param width Frame width
 * @param height Frame height
 * @return True if data was successfully transferred, false otherwise
 */
static bool copy_to_shared_memory(struct filter_data *filter, uint32_t width, uint32_t height)
{
	if (!filter->shmem_valid) {
		if (!open_shmem(filter, width, height)) {
			return false;
		}
	}

	if (filter->pBuf) {
		uint32_t *header = (uint32_t *)filter->pBuf;
		header[0] = width;
		header[1] = height;
		header[2] = width * 4;
		header[3] = filter->frame_counter++;
		memcpy((uint8_t *)filter->pBuf + 16, filter->image_data, width * height * 4);
		return true;
	} else {
		blog(LOG_ERROR, "Shared memory view is not mapped");
		filter->shmem_valid = false;
	}

	return false;
}

/**
 * Main rendering function that:
 * 1. Captures the video frame
 * 2. Shares it through shared memory
 * 3. Renders the frame to output
 *
 * @param data Pointer to the filter data
 * @param effect OBS effect
 */
static void filter_render(void *data, gs_effect_t *effect)
{
	struct filter_data *filter = data;
	if (!filter || !filter->is_valid) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	obs_source_t *target = obs_filter_get_target(filter->context);
	if (!target) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	uint32_t width = obs_source_get_width(target);
	uint32_t height = obs_source_get_height(target);

	if (width == 0 || height == 0) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	// Check if the frame dimensions have changed
	if (width != filter->width || height != filter->height) {
		// Close shared memory and recreate it with new dimensions
		close_shmem(filter);
		filter->width = width;
		filter->height = height;
		if (filter->staging)
			gs_stagesurface_destroy(filter->staging);
		filter->staging = gs_stagesurface_create(width, height, GS_BGRA);
		if (!filter->staging) {
			blog(LOG_ERROR, "Failed to allocate staging surface for %dx%d", width, height);
			obs_source_skip_video_filter(filter->context);
			return;
		}
		if (!filter->image_data) {
			filter->image_data = bzalloc(width * height * 4);
		} else {
			filter->image_data = brealloc(filter->image_data, width * height * 4);
		}
		if (!filter->image_data) {
			blog(LOG_ERROR, "Failed to allocate image data for %dx%d", width, height);
			obs_source_skip_video_filter(filter->context);
			return;
		}
		if (!open_shmem(filter, width, height)) {
			obs_source_skip_video_filter(filter->context);
			return;
		}
	}

	gs_texrender_reset(filter->render);

	if (gs_texrender_begin(filter->render, width, height)) {
		if (!effect)
			effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);

		struct vec4 clear_color;
		vec4_zero(&clear_color);
		gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
		gs_ortho(0.0f, (float)width, 0.0f, (float)height, -100.0f, 100.0f);

		/*
		 * Render the source through the standard filter pipeline rather than
		 * calling obs_source_video_render(target) on it directly. On Linux the
		 * direct call fails for PipeWire/DMA-BUF captures (screen/window
		 * capture) when nested inside our own texrender: the frame comes back
		 * black and OBS logs "No vertex shader specified" / "device_draw (GL)
		 * failed" every frame. process_filter_begin/end converts the source to
		 * a plain texture the same way built-in effect filters (e.g. Color
		 * Correction) do, which those captures render correctly. V4L2 / capture
		 * cards worked either way.
		 */
		if (obs_source_process_filter_begin(filter->context, GS_BGRA, OBS_NO_DIRECT_RENDERING)) {
			obs_source_process_filter_end(filter->context,
						      obs_get_base_effect(OBS_EFFECT_DEFAULT),
						      width, height);
		}
		gs_texrender_end(filter->render);

		gs_stage_texture(filter->staging, gs_texrender_get_texture(filter->render));
		uint8_t *data;
		uint32_t linesize;
		if (gs_stagesurface_map(filter->staging, &data, &linesize)) {
			for (uint32_t row = 0; row < height; row++) {
				memcpy(filter->image_data + (row * width * 4), data + (row * linesize), width * 4);
			}
			gs_stagesurface_unmap(filter->staging);
		}

		copy_to_shared_memory(filter, width, height);
	}

	if (!effect)
		effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);

	gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
	if (image) {
		gs_effect_set_texture(image, gs_texrender_get_texture(filter->render));
		while (gs_effect_loop(effect, "Draw"))
			gs_draw_sprite(gs_texrender_get_texture(filter->render), 0, width, height);
	}
}

/**
 * Destroys the filter data and releases all associated resources.
 * This function is called when the filter is destroyed.
 *
 * @param data Pointer to the filter data to be destroyed.
 */
static void filter_destroy(void *data)
{
	struct filter_data *filter = data;
	if (filter && filter->is_valid) {
		filter_instance_exists = false;
		if (filter->render)
			gs_texrender_destroy(filter->render);
		if (filter->staging)
			gs_stagesurface_destroy(filter->staging);
		if (filter->image_data)
			bfree(filter->image_data);
		close_shmem(filter);
		bfree(filter);
	}
}

/**
 * Source info structure that registers the filter with OBS
 */
struct obs_source_info image_capture_filter = {
	.id = "image_capture_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = filter_name,
	.create = filter_create,
	.destroy = filter_destroy,
	.get_properties = filter_properties,
	.video_render = filter_render,
};

/**
 * Module entry point
 * Registers the filter with OBS when the module is loaded
 *
 * @return True if the module was successfully loaded, false otherwise
 */
bool obs_module_load(void)
{
	obs_register_source(&image_capture_filter);
	return true;
}