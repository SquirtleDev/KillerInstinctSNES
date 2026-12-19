/* iOS presentation stub: the desktop OpenGL presenter is not compiled on
 * iOS (no desktop GL); the host presents through SDL's Metal renderer.
 * These inert definitions satisfy the host's OpenGL hook symbols, the
 * same shape as the framework's android_present.c. */
#include "util.h"
#include "desktop/opengl.h"
#include <stddef.h>
#include <string.h>

void OpenGLRenderer_Create(struct RendererFuncs *funcs) {
  memset(funcs, 0, sizeof(*funcs));
}
void snesrecomp_opengl_set_vsync(int interval) { (void)interval; }
void snesrecomp_opengl_capture_frame(uint32_t frame) { (void)frame; }
void snesrecomp_opengl_set_viewport(
    void (*compute)(int, int, int, int, SnesDisplayViewport *)) {
  (void)compute;
}
void snesrecomp_opengl_set_horizontal_scale(int scale) { (void)scale; }
void snesrecomp_opengl_video_info(const char **gpu, const char **vendor,
                                  const char **driver, int *vsync) {
  if (gpu) *gpu = "Metal (SDL)";
  if (vendor) *vendor = "Apple";
  if (driver) *driver = "metal";
  if (vsync) *vsync = 1;
}
int snesrecomp_opengl_hd_stats(struct SnesHdGpuStats *stats) {
  (void)stats;
  return 0;
}
int snesrecomp_opengl_shader_loaded(void) { return 0; }
void snesrecomp_opengl_set_hd_surface(
    int (*compose)(struct SnesHdGpu *, unsigned, unsigned, unsigned, int,
                   struct SnesHdGpuImage *)) {
  (void)compose;
}
void snesrecomp_opengl_set_hd_observer(void (*observe)(unsigned, unsigned)) {
  (void)observe;
}
void OpenGLRenderer_RequestScreenshot(void) {}
#if SNESRECOMP_STANDARD_REVIEW
unsigned char *OpenGLRenderer_ReadPresented(unsigned *width,
                                            unsigned *height) {
  if (width) *width = 0;
  if (height) *height = 0;
  return NULL;
}
#endif
/* Declared by host_main.c for the HD OSD path; no HD surface on iOS. */
struct SnesHdFrame;
void snesrecomp_opengl_set_hd(const struct SnesHdFrame *hd,
                              const uint32_t *osd, size_t pitch) {
  (void)hd; (void)osd; (void)pitch;
}
