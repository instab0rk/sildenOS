/* Pictures of a graphics card that has no screen: a layer for Vulkan, between a program and the driver of the card.
 *
 * In Steam's Linux the screen belongs to a window server that draws with the processor, so there is nothing that a card and the window server could share: no DRI3, no dmabuf. This layer makes the pictures of
 * a window (the "swapchain") itself. The program draws into ordinary pictures in the card's memory; the card copies each finished one into memory of the processor, and that same memory is handed to the X server
 * (MIT-SHM). Drivers are only asked for what every one of them has, so it is the same with the processor's drawing (lavapipe), and that is how it is tested.
 *
 * It is not even loaded unless SILDEN_PICTURES=1 (pictures.json). SILDEN_PICTURES_HOW=copy: the card writes into memory of its own choice, and the processor copies it from there; plain: also without memory shared with the X server.
 * SILDEN_PICTURES_HZ: pictures a second with vsync (60). SILDEN_PICTURES_SAY=1: says every two seconds and at the end how it goes. Only for windows of X11; a program that asks for one of Wayland gets the driver's own way. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>
#include <xcb/shm.h>
#include <xcb/xcb.h>
#define OUT __attribute__((visibility("default")))
#define KEY(h) (*(void **)(h))                                                  /* everything that belongs to one instance or device starts with the same pointer */
#define IFN(X) X(DestroyInstance) X(EnumerateDeviceExtensionProperties) X(GetPhysicalDeviceProperties) X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceQueueFamilyProperties) X(DestroySurfaceKHR) X(GetPhysicalDeviceSurfaceSupportKHR) \
    X(GetPhysicalDeviceSurfaceCapabilitiesKHR) X(GetPhysicalDeviceSurfaceFormatsKHR) X(GetPhysicalDeviceSurfacePresentModesKHR) X(GetPhysicalDeviceSurfaceCapabilities2KHR) X(GetPhysicalDeviceSurfaceFormats2KHR) X(GetPhysicalDevicePresentRectanglesKHR)
#define DFN(X) X(DestroyDevice) X(GetDeviceQueue) X(GetDeviceQueue2) X(QueueSubmit) X(QueueSubmit2) X(QueueSubmit2KHR) X(QueueBindSparse) X(QueueWaitIdle) X(DeviceWaitIdle) X(CreateSwapchainKHR) X(DestroySwapchainKHR) X(GetSwapchainImagesKHR) \
    X(AcquireNextImageKHR) X(AcquireNextImage2KHR) X(QueuePresentKHR) X(GetDeviceGroupSurfacePresentModesKHR) X(SetDebugUtilsObjectNameEXT) X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) X(BindImageMemory) X(CreateBuffer) \
    X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(AllocateMemory) X(FreeMemory) X(MapMemory) X(InvalidateMappedMemoryRanges) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) \
    X(EndCommandBuffer) X(CmdPipelineBarrier) X(CmdCopyImageToBuffer) X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(GetMemoryHostPointerPropertiesEXT) X(CreateGraphicsPipelines) X(CreateComputePipelines)
#define DECL(n) PFN_vk##n n;
typedef struct Inst { struct Inst *next; void *key; VkInstance h; PFN_vkGetInstanceProcAddr gipa; uint32_t api; IFN(DECL) } Inst;
typedef struct Dev { struct Dev *next; void *key; VkDevice h; VkPhysicalDevice phys; Inst *in; PFN_vkGetDeviceProcAddr gdpa; PFN_vkSetDeviceLoaderData own; VkPhysicalDeviceMemoryProperties mem; VkQueue q; pthread_mutex_t ql;      /* q: the queue that says "this picture is free"; ql: only one at a time may use it */
    int host; struct { VkQueue q; uint32_t fam; } qs[64]; int nq; DFN(DECL) } Dev;
typedef struct Surf { struct Surf *next; xcb_connection_t *x; xcb_window_t win; int shm; } Surf;
enum { FREE, TAKEN, WAITS };                                                    /* a picture: free, with the program, on its way to the screen */
typedef struct { VkImage img; VkDeviceMemory mem, bmem; VkBuffer buf; VkFence done; VkCommandBuffer cmd; uint32_t fam; int st, submitted; uint8_t *map, *shm; xcb_shm_seg_t seg; size_t len; int straight; uint64_t came, gap; } Pic;      /* straight: the card writes into what the X server reads */
typedef struct Sc { struct Sc *next; Dev *d; Surf *s; int w, h, depth, n, fifo, quit, retired, lost, other; xcb_gcontext_t gc; Pic *p; uint32_t *line; int nline, coherent; VkCommandPool pool[16]; pthread_mutex_t l; pthread_cond_t c; pthread_t t; uint64_t per, slot; struct { uint32_t shown, left; uint64_t wait, copy, put, born, said, came, seen; int lines; } st; } Sc;
static Inst *insts; static Dev *devs; static Surf *surfs; static Sc *scs; static pthread_mutex_t big = PTHREAD_MUTEX_INITIALIZER; static int hz = 60, say, plain, nostraight;
static uint64_t now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
#define FIND(T, list, test) ({ T *f_; pthread_mutex_lock(&big); for (f_ = list; f_ && !(test); f_ = f_->next); pthread_mutex_unlock(&big); f_; })
static Inst *inst_of(void *h) { void *k = KEY(h); return FIND(Inst, insts, f_->key == k); }
static Dev *dev_of(void *h) { void *k = KEY(h); return FIND(Dev, devs, f_->key == k); }
static Surf *surf_of(VkSurfaceKHR h) { return FIND(Surf, surfs, (uint64_t)(uintptr_t)f_ == (uint64_t)h); }                /* 0: not one of ours */
static Sc *sc_of(VkSwapchainKHR h) { return FIND(Sc, scs, (uint64_t)(uintptr_t)f_ == (uint64_t)h); }
#define ADD(list, o) do { pthread_mutex_lock(&big); (o)->next = list; list = o; pthread_mutex_unlock(&big); } while (0)
#define DEL(T, list, o) do { T **q_; pthread_mutex_lock(&big); for (q_ = &list; *q_ && *q_ != (o); q_ = &(*q_)->next); if (*q_) *q_ = (o)->next; pthread_mutex_unlock(&big); } while (0)

/* ---- the X server: with a connection of our own, so that the program's is left in peace. The libraries are the ones that the program has or can have ---- */
#define XFN(X) X(xcb_connect) X(xcb_disconnect) X(xcb_connection_has_error) X(xcb_generate_id) X(xcb_get_geometry) X(xcb_get_geometry_reply) X(xcb_create_gc) X(xcb_free_gc) X(xcb_put_image) X(xcb_request_check) X(xcb_query_extension) X(xcb_query_extension_reply) X(xcb_get_maximum_request_length) X(xcb_flush)
#define SFN(X) X(xcb_shm_query_version) X(xcb_shm_query_version_reply) X(xcb_shm_attach_fd_checked) X(xcb_shm_detach) X(xcb_shm_put_image)
#define XDECL(n) static __typeof__(n) *p_##n;
XFN(XDECL) SFN(XDECL)
static int x_there(void) {
    static int r; void *a; pthread_mutex_lock(&big);
    if (!r) { r = 1; a = dlopen("libxcb.so.1", RTLD_NOW);
#define XGET(n) if (!a || !(p_##n = (__typeof__(p_##n))dlsym(a, #n))) r = -1;
        XFN(XGET)
        a = dlopen("libxcb-shm.so.0", RTLD_NOW); if (!a) plain = 1; else {
#define SGET(n) if (!(p_##n = (__typeof__(p_##n))dlsym(a, #n))) plain = 1;
            SFN(SGET) } }
    pthread_mutex_unlock(&big); return r > 0;
}
static VkResult surf_new(uint32_t win, VkSurfaceKHR *out) {
    Surf *s = calloc(1, sizeof *s); if (!s) return VK_ERROR_OUT_OF_HOST_MEMORY; s->win = win; s->x = p_xcb_connect(0, 0);
    if (p_xcb_connection_has_error(s->x)) { p_xcb_disconnect(s->x); free(s); return VK_ERROR_INITIALIZATION_FAILED; }
    if (!plain) { xcb_query_extension_reply_t *e = p_xcb_query_extension_reply(s->x, p_xcb_query_extension(s->x, 7, "MIT-SHM"), 0); if (e && e->present) { xcb_shm_query_version_reply_t *v = p_xcb_shm_query_version_reply(s->x, p_xcb_shm_query_version(s->x), 0); s->shm = v && (v->major_version > 1 || v->minor_version >= 2); free(v); } free(e); }
    ADD(surfs, s); *out = (VkSurfaceKHR)(uintptr_t)s; return VK_SUCCESS;
}
static int size_of(Surf *s, int *w, int *h, int *depth) { xcb_get_geometry_reply_t *g = p_xcb_get_geometry_reply(s->x, p_xcb_get_geometry(s->x, s->win), 0); if (!g) return 0; *w = g->width; *h = g->height; *depth = g->depth; free(g); return 1; }      /* also: the X server is done with everything that was asked before */
static VkResult put(Sc *c, Pic *p) {
    Surf *s = c->s; int w, h, d;
    if (p->seg) p_xcb_shm_put_image(s->x, s->win, c->gc, c->w, c->h, 0, 0, c->w, c->h, 0, 0, c->depth, XCB_IMAGE_FORMAT_Z_PIXMAP, 0, p->seg, 0);
    else { uint32_t most = p_xcb_get_maximum_request_length(s->x), row = c->w * 4; int n = (int)(((uint64_t)most * 4 - 64) / row), y; if (n < 1) return VK_ERROR_SURFACE_LOST_KHR; if ((uint64_t)n * row > 4 << 20) n = (4 << 20) / row;
        for (y = 0; y < c->h; y += n) { int k = c->h - y < n ? c->h - y : n; p_xcb_put_image(s->x, XCB_IMAGE_FORMAT_Z_PIXMAP, s->win, c->gc, c->w, k, 0, y, 0, c->depth, k * row, p->map + (size_t)y * row); } }
    if (!size_of(s, &w, &h, &d)) return VK_ERROR_SURFACE_LOST_KHR; return w != c->w || h != c->h ? VK_SUBOPTIMAL_KHR : VK_SUCCESS;
}

/* ---- what the program is told about a window ---- */
typedef struct { VkStructureType t; const void *next; VkFlags f; void *dpy; unsigned long win; } XlibInfo; typedef struct { VkStructureType t; const void *next; VkFlags f; void *con; uint32_t win; } XcbInfo;
typedef VkResult (*MakeSurf)(VkInstance, const void *, const VkAllocationCallbacks *, VkSurfaceKHR *);
static VkResult CreateXlibSurfaceKHR(VkInstance in, const XlibInfo *i, const VkAllocationCallbacks *a, VkSurfaceKHR *o) { return x_there() ? surf_new((uint32_t)i->win, o) : ((MakeSurf)inst_of(in)->gipa(in, "vkCreateXlibSurfaceKHR"))(in, i, a, o); }
static VkResult CreateXcbSurfaceKHR(VkInstance in, const XcbInfo *i, const VkAllocationCallbacks *a, VkSurfaceKHR *o) { return x_there() ? surf_new(i->win, o) : ((MakeSurf)inst_of(in)->gipa(in, "vkCreateXcbSurfaceKHR"))(in, i, a, o); }
static void DestroySurfaceKHR(VkInstance in, VkSurfaceKHR h, const VkAllocationCallbacks *a) { Surf *s = surf_of(h); if (!s) { inst_of(in)->DestroySurfaceKHR(in, h, a); return; } DEL(Surf, surfs, s); p_xcb_disconnect(s->x); free(s); }
static VkBool32 can(VkPhysicalDevice p, uint32_t fam) { VkQueueFamilyProperties q[32]; uint32_t n = 32; inst_of(p)->GetPhysicalDeviceQueueFamilyProperties(p, &n, q); return fam < n && (q[fam].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT)); }
static VkBool32 GetPhysicalDeviceXlibPresentationSupportKHR(VkPhysicalDevice p, uint32_t fam, void *dpy, unsigned long v) { return can(p, fam); }
static VkBool32 GetPhysicalDeviceXcbPresentationSupportKHR(VkPhysicalDevice p, uint32_t fam, void *con, uint32_t v) { return can(p, fam); }
static VkResult GetPhysicalDeviceSurfaceSupportKHR(VkPhysicalDevice p, uint32_t fam, VkSurfaceKHR h, VkBool32 *o) { if (!surf_of(h)) return inst_of(p)->GetPhysicalDeviceSurfaceSupportKHR(p, fam, h, o); *o = can(p, fam); return VK_SUCCESS; }
static VkResult GetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice p, VkSurfaceKHR sh, VkSurfaceCapabilitiesKHR *o) {
    Surf *s = surf_of(sh); int w, h, d; if (!s) return inst_of(p)->GetPhysicalDeviceSurfaceCapabilitiesKHR(p, sh, o); if (!size_of(s, &w, &h, &d)) return VK_ERROR_SURFACE_LOST_KHR;
    memset(o, 0, sizeof *o); o->minImageCount = 3; o->maxImageCount = 16; o->currentExtent = o->minImageExtent = o->maxImageExtent = (VkExtent2D){ w, h }; o->maxImageArrayLayers = 1; o->supportedTransforms = o->currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    o->supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR | VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR; o->supportedUsageFlags = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT; return VK_SUCCESS;
}
static VkResult GetPhysicalDeviceSurfaceCapabilities2KHR(VkPhysicalDevice p, const VkPhysicalDeviceSurfaceInfo2KHR *i, VkSurfaceCapabilities2KHR *o) {
    if (!surf_of(i->surface)) return inst_of(p)->GetPhysicalDeviceSurfaceCapabilities2KHR(p, i, o);
    for (VkBaseOutStructure *e = o->pNext; e; e = e->pNext) {
        if (e->sType == VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_COMPATIBILITY_EXT) { VkSurfacePresentModeCompatibilityEXT *m = (void *)e; VkPresentModeKHR f = VK_PRESENT_MODE_FIFO_KHR; for (const VkBaseInStructure *b = i->pNext; b; b = b->pNext) if (b->sType == VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_EXT) f = ((const VkSurfacePresentModeEXT *)b)->presentMode; if (m->pPresentModes && m->presentModeCount) m->pPresentModes[0] = f; m->presentModeCount = 1; }
        if (e->sType == VK_STRUCTURE_TYPE_SURFACE_PRESENT_SCALING_CAPABILITIES_EXT) { VkSurfacePresentScalingCapabilitiesEXT *m = (void *)e; m->supportedPresentScaling = m->supportedPresentGravityX = m->supportedPresentGravityY = 0; } }
    return GetPhysicalDeviceSurfaceCapabilitiesKHR(p, i->surface, &o->surfaceCapabilities);
}
static const VkFormat formats[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB }; static const VkPresentModeKHR modes[] = { VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR };
#define LIST(total, set) uint32_t i_, k_ = total; if (!o) { *n = k_; return VK_SUCCESS; } if (*n > k_) *n = k_; for (i_ = 0; i_ < *n; i_++) { set; } return *n < k_ ? VK_INCOMPLETE : VK_SUCCESS;
static VkResult GetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice p, VkSurfaceKHR h, uint32_t *n, VkSurfaceFormatKHR *o) { if (!surf_of(h)) return inst_of(p)->GetPhysicalDeviceSurfaceFormatsKHR(p, h, n, o); LIST(2, (o[i_].format = formats[i_], o[i_].colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)) }
static VkResult GetPhysicalDeviceSurfaceFormats2KHR(VkPhysicalDevice p, const VkPhysicalDeviceSurfaceInfo2KHR *s, uint32_t *n, VkSurfaceFormat2KHR *o) { if (!surf_of(s->surface)) return inst_of(p)->GetPhysicalDeviceSurfaceFormats2KHR(p, s, n, o); LIST(2, (o[i_].surfaceFormat.format = formats[i_], o[i_].surfaceFormat.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)) }
static VkResult GetPhysicalDeviceSurfacePresentModesKHR(VkPhysicalDevice p, VkSurfaceKHR h, uint32_t *n, VkPresentModeKHR *o) { if (!surf_of(h)) return inst_of(p)->GetPhysicalDeviceSurfacePresentModesKHR(p, h, n, o); LIST(3, o[i_] = modes[i_]) }
static VkResult GetPhysicalDevicePresentRectanglesKHR(VkPhysicalDevice p, VkSurfaceKHR sh, uint32_t *n, VkRect2D *o) { Surf *s = surf_of(sh); int w, h, d; if (!s) return inst_of(p)->GetPhysicalDevicePresentRectanglesKHR(p, sh, n, o); if (!size_of(s, &w, &h, &d)) return VK_ERROR_SURFACE_LOST_KHR; LIST(1, (o[i_] = (VkRect2D){ { 0, 0 }, { w, h } })) }
/* what a driver can do with its own swapchains, but not with ours: programs have to find it missing */
static const char *const hidden[] = { "VK_KHR_present_id", "VK_KHR_present_id2", "VK_KHR_present_wait", "VK_KHR_present_wait2", "VK_EXT_swapchain_maintenance1", "VK_KHR_swapchain_maintenance1", "VK_EXT_present_mode_fifo_latest_ready", "VK_KHR_present_mode_fifo_latest_ready", "VK_EXT_present_timing", "VK_GOOGLE_display_timing", "VK_EXT_hdr_metadata",
    "VK_KHR_shared_presentable_image", "VK_EXT_display_control", "VK_KHR_display_swapchain", "VK_EXT_full_screen_exclusive", "VK_AMD_display_native_hdr", "VK_EXT_image_compression_control_swapchain", "VK_NV_present_barrier", "VK_NV_present_metering", "VK_NV_low_latency2", 0 };
/* Ray tracing, CUDA and optical flow need a second driver of NVIDIA's (nvidia-uvm). Without it no device can be made with them, and a game that is told of them does not start. What belongs to them goes too */
static int lacks(const char *x) {
    static const char *const of[] = { "ray_tracing", "ray_query", "acceleration_structure", "micromap", "_cuda_", "optical_flow", "NVX_binary_import", "NVX_image_view_handle", 0 }; static int uvm = -1; int i;
    if (uvm < 0) uvm = access("/dev/nvidiactl", F_OK) != 0 || access("/dev/nvidia-uvm", F_OK) == 0; for (i = 0; !uvm && of[i]; i++) if (strstr(x, of[i])) return 1; return 0;
}
static VkResult EnumerateDeviceExtensionProperties(VkPhysicalDevice p, const char *layer, uint32_t *n, VkExtensionProperties *o) {
    Inst *in = inst_of(p); VkExtensionProperties *a; uint32_t k = 0, i, m = 0; VkResult r; if (layer && !strcmp(layer, "VK_LAYER_SILDEN_pictures")) { *n = 0; return VK_SUCCESS; } if (layer) return in->EnumerateDeviceExtensionProperties(p, layer, n, o);
    if ((r = in->EnumerateDeviceExtensionProperties(p, 0, &k, 0)) < 0) return r; if (!(a = calloc(k + 1, sizeof *a))) return VK_ERROR_OUT_OF_HOST_MEMORY; if ((r = in->EnumerateDeviceExtensionProperties(p, 0, &k, a)) < 0) { free(a); return r; } for (i = 0; i < k; i++) if (lacks(a[i].extensionName)) a[i--] = a[--k];
    for (i = 0; i < k; i++) { int j; for (j = 0; hidden[j] && strcmp(hidden[j], a[i].extensionName); j++); if (!hidden[j]) a[m++] = a[i]; }
    if (!o) *n = m, r = VK_SUCCESS; else { r = *n < m ? VK_INCOMPLETE : VK_SUCCESS; if (*n > m) *n = m; memcpy(o, a, *n * sizeof *a); } free(a); return r;
}

/* ---- the pictures ---- */
static int memtype(Dev *d, uint32_t bits, VkMemoryPropertyFlags want) { uint32_t i; for (i = 0; i < d->mem.memoryTypeCount; i++) if (bits >> i & 1 && (d->mem.memoryTypes[i].propertyFlags & want) == want) return (int)i; return -1; }
static void pic_end(Sc *c, Pic *p) {
    Dev *d = c->d; if (p->img) d->DestroyImage(d->h, p->img, 0); if (p->mem) d->FreeMemory(d->h, p->mem, 0); if (p->buf) d->DestroyBuffer(d->h, p->buf, 0); if (p->bmem) d->FreeMemory(d->h, p->bmem, 0); if (p->done) d->DestroyFence(d->h, p->done, 0);
    if (p->seg) p_xcb_shm_detach(c->s->x, p->seg); if (p->shm) munmap(p->shm, p->len);
}
static VkResult buf_new(Dev *d, Pic *p, int host) {                             /* host: it lies in p->shm */
    VkExternalMemoryBufferCreateInfo e = { VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT }; VkBufferCreateInfo b = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, host ? &e : 0, 0, p->len, VK_BUFFER_USAGE_TRANSFER_DST_BIT };
    VkImportMemoryHostPointerInfoEXT im = { VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, p->shm }; VkMemoryHostPointerPropertiesEXT hp = { VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT }; VkMemoryRequirements m; int t; VkResult r;
    if ((r = d->CreateBuffer(d->h, &b, 0, &p->buf))) { p->buf = 0; return r; } d->GetBufferMemoryRequirements(d->h, p->buf, &m); r = VK_ERROR_FEATURE_NOT_PRESENT;
    if (host) { if (m.size > p->len || d->GetMemoryHostPointerPropertiesEXT(d->h, im.handleType, p->shm, &hp) || (t = memtype(d, m.memoryTypeBits & hp.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) < 0) goto bad; m.size = p->len; }
    else if ((t = memtype(d, m.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) < 0 && (t = memtype(d, m.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) < 0) goto bad;      /* cached: reading anything else is very slow */
    { VkMemoryAllocateInfo a = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, host ? &im : 0, m.size, t }; if ((r = d->AllocateMemory(d->h, &a, 0, &p->bmem))) { p->bmem = 0; goto bad; } }
    if ((r = d->BindBufferMemory(d->h, p->buf, p->bmem, 0)) || (!host && (r = d->MapMemory(d->h, p->bmem, 0, VK_WHOLE_SIZE, 0, (void **)&p->map)))) goto bad;
    if (host) p->map = p->shm; p->straight = host; return VK_SUCCESS;
bad: if (p->bmem) d->FreeMemory(d->h, p->bmem, 0); d->DestroyBuffer(d->h, p->buf, 0); p->buf = 0; p->bmem = 0; return r;
}
static VkResult pic_new(Sc *c, Pic *p, const VkSwapchainCreateInfoKHR *i) {
    Dev *d = c->d; VkMemoryRequirements m; int t; VkResult r; const VkBaseInStructure *b; VkImageFormatListCreateInfo fl; VkFenceCreateInfo f = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkImageCreateInfo ii = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, 0, 0, VK_IMAGE_TYPE_2D, i->imageFormat, { c->w, c->h, 1 }, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, i->imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, i->imageSharingMode, i->queueFamilyIndexCount, i->pQueueFamilyIndices, VK_IMAGE_LAYOUT_UNDEFINED };
    if (i->flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR) { ii.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT; for (b = i->pNext; b; b = b->pNext) if (b->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO) fl = *(const VkImageFormatListCreateInfo *)b, fl.pNext = 0, ii.pNext = &fl; }
    if ((r = d->CreateImage(d->h, &ii, 0, &p->img))) { p->img = 0; return r; } d->GetImageMemoryRequirements(d->h, p->img, &m); if ((t = memtype(d, m.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) < 0 && (t = memtype(d, m.memoryTypeBits, 0)) < 0) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    { VkMemoryDedicatedAllocateInfo de = { VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, 0, p->img }; VkMemoryAllocateInfo a = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, d->in->api >= VK_API_VERSION_1_1 ? &de : 0, m.size, t }; if ((r = d->AllocateMemory(d->h, &a, 0, &p->mem))) { p->mem = 0; return r; } }
    if ((r = d->BindImageMemory(d->h, p->img, p->mem, 0)) || (r = d->CreateFence(d->h, &f, 0, &p->done))) return r; p->len = ((size_t)c->w * c->h * 4 + 65535) & ~(size_t)65535;
    if (c->s->shm) { int h = memfd_create("picture", MFD_CLOEXEC); xcb_generic_error_t *e; if (h >= 0 && ftruncate(h, p->len)) close(h), h = -1; if (h >= 0) { p->shm = mmap(0, p->len, PROT_READ | PROT_WRITE, MAP_SHARED, h, 0); if (p->shm == MAP_FAILED) p->shm = 0, close(h), h = -1; }
        if (h >= 0) { p->seg = p_xcb_generate_id(c->s->x); if ((e = p_xcb_request_check(c->s->x, p_xcb_shm_attach_fd_checked(c->s->x, p->seg, h, 1)))) free(e), p->seg = 0, munmap(p->shm, p->len), p->shm = 0; } }       /* xcb closes h */
    if (p->shm && d->host && !nostraight && !buf_new(d, p, 1)) return VK_SUCCESS;
    return buf_new(d, p, 0);
}
static void how(Sc *c) {
    uint32_t n = c->st.shown; if (!n) return;
    fprintf(stderr, "pictures: %d x %d, %u shown and %u left out in %u ms; each: %u us for the card, %u us to copy, %u us for the X server; %s\n", c->w, c->h, n, c->st.left, (unsigned)((now() - c->st.born) / 1000000), (unsigned)(c->st.wait / 1000 / (n + c->st.left)), (unsigned)(c->st.copy / 1000 / n), (unsigned)(c->st.put / 1000 / n), c->p[0].straight ? "straight into the X server's memory" : c->p[0].shm ? "copied" : "sent");
}
/* With SILDEN_PICTURES_SAY also each picture that comes late, and what there was to do meanwhile: pipelines (shaders) that were made and memory of the card that was asked for, in all threads together */
static uint64_t made_n, made_ns, mem_n, mem_ns, mem_b;
#define ADD_(v, x) __atomic_fetch_add(&(v), (x), __ATOMIC_RELAXED)
#define TAKE_(v) __atomic_exchange_n(&(v), 0, __ATOMIC_RELAXED)
static VkResult AllocateMemory(VkDevice h, const VkMemoryAllocateInfo *i, const VkAllocationCallbacks *a, VkDeviceMemory *o) { uint64_t t = now(); VkResult r = dev_of(h)->AllocateMemory(h, i, a, o); ADD_(mem_ns, now() - t); ADD_(mem_n, 1); ADD_(mem_b, i->allocationSize); return r; }
static VkResult CreateGraphicsPipelines(VkDevice h, VkPipelineCache k, uint32_t n, const VkGraphicsPipelineCreateInfo *i, const VkAllocationCallbacks *a, VkPipeline *o) { uint64_t t = now(); VkResult r = dev_of(h)->CreateGraphicsPipelines(h, k, n, i, a, o); ADD_(made_ns, now() - t); ADD_(made_n, n); return r; }
static VkResult CreateComputePipelines(VkDevice h, VkPipelineCache k, uint32_t n, const VkComputePipelineCreateInfo *i, const VkAllocationCallbacks *a, VkPipeline *o) { uint64_t t = now(); VkResult r = dev_of(h)->CreateComputePipelines(h, k, n, i, a, o); ADD_(made_ns, now() - t); ADD_(made_n, n); return r; }
static void late(Sc *c, Pic *p, uint64_t card, uint64_t copy, uint64_t put_) {      /* under c->l */
    uint64_t t = now(), d = t - c->st.seen, mn = TAKE_(made_n), mt = TAKE_(made_ns), gn = TAKE_(mem_n), gt = TAKE_(mem_ns), gb = TAKE_(mem_b); int first = !c->st.seen; c->st.seen = t; if (first || d < 30000000ull || c->st.lines >= 3000) return; c->st.lines++;
#define MS(x) (unsigned)((x) / 1000000)
    fprintf(stderr, "late: at %u.%03u s, %u ms after the one before; the program took %u, %u from there to the screen, the card was waited for %u, copy %u, X server %u; %u pipelines %u ms, memory %u times %u MB %u ms\n", MS(t) / 1000, MS(t) % 1000, MS(d), MS(p->gap), MS(t - p->came), MS(card), MS(copy), MS(put_), (unsigned)mn, MS(mt), (unsigned)gn, (unsigned)(gb >> 20), MS(gt));
}
/* The thread of a window: waits until the card is done with a picture, and until it is its turn, and gives it to the X server. With vsync every picture is shown, one after the other; without, the newest one each time */
static void *shower(void *v) {
    Sc *c = v; Dev *d = c->d; uint64_t t, u, card; Pic *p; int i; VkResult r;
    pthread_mutex_lock(&c->l);
    for (;;) {
        while (!c->nline && !c->quit) pthread_cond_wait(&c->c, &c->l); if (c->quit) break;
        i = c->line[0]; p = &c->p[i]; c->nline--; memmove(c->line, c->line + 1, c->nline * sizeof *c->line); pthread_mutex_unlock(&c->l);
        t = now(); while ((r = d->WaitForFences(d->h, 1, &p->done, 1, 200000000ull)) == VK_TIMEOUT && !c->quit); card = now() - t; c->st.wait += card;
        pthread_mutex_lock(&c->l); if (r) { if (r < 0) c->lost = r; if (c->quit) break; goto free_; } p->submitted = 0;
        while (!c->quit && !c->retired && (t = now()) < c->slot && (c->fifo || !c->nline)) { struct timespec w = { c->slot / 1000000000, c->slot % 1000000000 }; pthread_cond_clockwait(&c->c, &c->l, CLOCK_MONOTONIC, &w); }
        if (c->quit) break; if (c->retired || c->lost || (!c->fifo && c->nline && now() < c->slot)) { c->st.left++; goto free_; }
        t = now(); c->slot = t - c->slot < c->per ? c->slot + c->per : t + c->per; pthread_mutex_unlock(&c->l);
        if (!p->straight) { if (!c->coherent) { VkMappedMemoryRange m = { VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, 0, p->bmem, 0, VK_WHOLE_SIZE }; d->InvalidateMappedMemoryRanges(d->h, 1, &m); } if (p->shm) memcpy(p->shm, p->map, (size_t)c->w * c->h * 4); }
        u = now(); r = put(c, p); pthread_mutex_lock(&c->l); c->st.copy += u - t; c->st.put += now() - u; c->st.shown++; if (say) late(c, p, card, u - t, now() - u); if (r < 0) c->lost = r; c->other = r == VK_SUBOPTIMAL_KHR; if (say && now() - c->st.said > 2000000000ull) { how(c); c->st.said = now(); }
    free_: p->st = FREE; pthread_cond_broadcast(&c->c);
    }
    pthread_mutex_unlock(&c->l); return 0;
}
static void sc_end(Sc *c) {
    Dev *d = c->d; int i; if (c->t) { pthread_mutex_lock(&c->l); c->quit = 1; pthread_cond_broadcast(&c->c); pthread_mutex_unlock(&c->l); pthread_join(c->t, 0); }
    for (i = 0; c->p && i < c->n; i++) if (c->p[i].submitted) d->WaitForFences(d->h, 1, &c->p[i].done, 1, 5000000000ull);
    if (say) how(c);
    for (i = 0; c->p && i < c->n; i++) pic_end(c, &c->p[i]); for (i = 0; i < 16; i++) if (c->pool[i]) d->DestroyCommandPool(d->h, c->pool[i], 0); if (c->gc) p_xcb_free_gc(c->s->x, c->gc); p_xcb_flush(c->s->x); free(c->p); free(c->line); free(c);
}
static VkResult CreateSwapchainKHR(VkDevice h, const VkSwapchainCreateInfoKHR *i, const VkAllocationCallbacks *a, VkSwapchainKHR *o) {
    Dev *d = dev_of(h); Surf *s = surf_of(i->surface); Sc *c, *old; int k, w, hh; VkResult r = VK_SUCCESS; pthread_attr_t at; sigset_t all, was; if (!s) return d->CreateSwapchainKHR(h, i, a, o);
    if ((old = sc_of(i->oldSwapchain))) { pthread_mutex_lock(&old->l); old->retired = 1; pthread_cond_broadcast(&old->c); pthread_mutex_unlock(&old->l); }
    if (!(c = calloc(1, sizeof *c))) return VK_ERROR_OUT_OF_HOST_MEMORY; c->d = d; c->s = s; c->w = i->imageExtent.width; c->h = i->imageExtent.height; c->n = i->minImageCount < 3 ? 3 : i->minImageCount; c->fifo = i->presentMode == VK_PRESENT_MODE_FIFO_KHR || i->presentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR; c->per = 1000000000ull / hz; c->coherent = 0; c->st.said = c->st.born = now();
    pthread_mutex_init(&c->l, 0); pthread_cond_init(&c->c, 0); c->p = calloc(c->n, sizeof *c->p); c->line = calloc(c->n, sizeof *c->line); if (!c->p || !c->line) r = VK_ERROR_OUT_OF_HOST_MEMORY; else if (!size_of(s, &w, &hh, &c->depth)) r = VK_ERROR_SURFACE_LOST_KHR; else if (c->depth != 24 && c->depth != 32) r = VK_ERROR_INITIALIZATION_FAILED;
    if (!r) { c->gc = p_xcb_generate_id(s->x); p_xcb_create_gc(s->x, c->gc, s->win, 0, 0); } for (k = 0; !r && k < c->n; k++) r = pic_new(c, &c->p[k], i);
    if (!r) { sigfillset(&all); pthread_sigmask(SIG_SETMASK, &all, &was); pthread_attr_init(&at); pthread_attr_setstacksize(&at, 256 << 10); if (pthread_create(&c->t, &at, shower, c)) c->t = 0, r = VK_ERROR_OUT_OF_HOST_MEMORY; pthread_attr_destroy(&at); pthread_sigmask(SIG_SETMASK, &was, 0); }
    if (r) { sc_end(c); return r; } ADD(scs, c); *o = (VkSwapchainKHR)(uintptr_t)c; return VK_SUCCESS;
}
static void DestroySwapchainKHR(VkDevice h, VkSwapchainKHR sh, const VkAllocationCallbacks *a) { Sc *c = sc_of(sh); if (!sh) return; if (!c) { dev_of(h)->DestroySwapchainKHR(h, sh, a); return; } DEL(Sc, scs, c); sc_end(c); }
static VkResult GetSwapchainImagesKHR(VkDevice h, VkSwapchainKHR sh, uint32_t *n, VkImage *o) { Sc *c = sc_of(sh); if (!c) return dev_of(h)->GetSwapchainImagesKHR(h, sh, n, o); LIST((uint32_t)c->n, o[i_] = c->p[i_].img) }
static VkResult acquire(Dev *d, Sc *c, uint64_t wait, VkSemaphore sem, VkFence f, uint32_t *o) {
    uint64_t end = now(); int i; VkResult r; end = wait > ~0ull - end ? ~0ull : end + wait; pthread_mutex_lock(&c->l);
    for (;;) { if (c->retired) r = VK_ERROR_OUT_OF_DATE_KHR; else r = c->lost; if (r) { pthread_mutex_unlock(&c->l); return r; } for (i = 0; i < c->n && c->p[i].st != FREE; i++); if (i < c->n) break;
        if (!wait || now() >= end) { pthread_mutex_unlock(&c->l); return wait ? VK_TIMEOUT : VK_NOT_READY; } { uint64_t e = end > now() + 1000000000ull ? now() + 1000000000ull : end; struct timespec w = { e / 1000000000, e % 1000000000 }; pthread_cond_clockwait(&c->c, &c->l, CLOCK_MONOTONIC, &w); } }
    c->p[i].st = TAKEN; r = c->other ? VK_SUBOPTIMAL_KHR : VK_SUCCESS; pthread_mutex_unlock(&c->l); *o = i;
    { VkSubmitInfo s = { VK_STRUCTURE_TYPE_SUBMIT_INFO, .signalSemaphoreCount = 1, .pSignalSemaphores = &sem }; VkResult q; pthread_mutex_lock(&d->ql); q = d->QueueSubmit(d->q, sem ? 1 : 0, &s, f); pthread_mutex_unlock(&d->ql); if (q) { pthread_mutex_lock(&c->l); c->p[i].st = FREE; pthread_mutex_unlock(&c->l); return q; } }
    return r;
}
static VkResult AcquireNextImageKHR(VkDevice h, VkSwapchainKHR sh, uint64_t t, VkSemaphore s, VkFence f, uint32_t *o) { Dev *d = dev_of(h); Sc *c = sc_of(sh); return c ? acquire(d, c, t, s, f, o) : d->AcquireNextImageKHR(h, sh, t, s, f, o); }
static VkResult AcquireNextImage2KHR(VkDevice h, const VkAcquireNextImageInfoKHR *i, uint32_t *o) { Dev *d = dev_of(h); Sc *c = sc_of(i->swapchain); return c ? acquire(d, c, i->timeout, i->semaphore, i->fence, o) : d->AcquireNextImage2KHR(h, i, o); }
/* the copy from the picture to the processor's memory, as the card shall do it */
static VkResult record(Sc *c, Pic *p, uint32_t fam) {
    Dev *d = c->d; VkResult r; VkCommandBufferBeginInfo b = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; if (p->cmd && p->fam == fam) return VK_SUCCESS; if (fam >= 16) return VK_ERROR_INITIALIZATION_FAILED;
    if (!c->pool[fam]) { VkCommandPoolCreateInfo i = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, 0, fam }; if ((r = d->CreateCommandPool(d->h, &i, 0, &c->pool[fam]))) { c->pool[fam] = 0; return r; } }
    { VkCommandBufferAllocateInfo i = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, c->pool[fam], VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 }; VkCommandBuffer n; if ((r = d->AllocateCommandBuffers(d->h, &i, &n)) || (r = d->own(d->h, n))) return r; p->cmd = 0; if ((r = d->BeginCommandBuffer(n, &b))) return r;
        VkImageMemoryBarrier m = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, p->img, all };
        VkBufferImageCopy cp = { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { c->w, c->h, 1 } }; VkBufferMemoryBarrier bm = { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, p->buf, 0, VK_WHOLE_SIZE };
        d->CmdPipelineBarrier(n, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &m); d->CmdCopyImageToBuffer(n, p->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p->buf, 1, &cp);
        m.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT; m.dstAccessMask = 0; m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; m.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; d->CmdPipelineBarrier(n, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &m);
        d->CmdPipelineBarrier(n, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, 0, 1, &bm, 0, 0); if ((r = d->EndCommandBuffer(n))) return r; p->cmd = n; p->fam = fam; }
    return VK_SUCCESS;
}
static VkResult QueuePresentKHR(VkQueue q, const VkPresentInfoKHR *i) {
    Dev *d = dev_of(q); uint32_t k, j, fam = 0; VkResult all = VK_SUCCESS; VkPipelineStageFlags st[32]; if (!i->swapchainCount || !sc_of(i->pSwapchains[0])) return d->QueuePresentKHR(q, i);
    pthread_mutex_lock(&big); for (k = 0; k < (uint32_t)d->nq; k++) if (d->qs[k].q == q) fam = d->qs[k].fam; pthread_mutex_unlock(&big); for (j = 0; j < 32; j++) st[j] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    for (k = 0; k < i->swapchainCount; k++) {
        Sc *c = sc_of(i->pSwapchains[k]); Pic *p; VkResult r = VK_ERROR_SURFACE_LOST_KHR; if (!c) goto next; p = &c->p[i->pImageIndices[k]]; pthread_mutex_lock(&c->l); r = c->retired ? VK_ERROR_OUT_OF_DATE_KHR : c->lost; pthread_mutex_unlock(&c->l);
        { int no = r < 0; VkSubmitInfo s = { VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, k ? 0 : i->waitSemaphoreCount, i->pWaitSemaphores, st, 1, &p->cmd }; if (s.waitSemaphoreCount > 32) { r = VK_ERROR_INITIALIZATION_FAILED; no = 1; s.waitSemaphoreCount = 32; } if (no) s.commandBufferCount = 0; else if ((r = record(c, p, fam)) || (r = d->ResetFences(d->h, 1, &p->done))) goto next;
            pthread_mutex_lock(&d->ql); { VkResult e = d->QueueSubmit(q, 1, &s, no ? 0 : p->done); if (e) r = e, no = 1; } pthread_mutex_unlock(&d->ql);                              /* also without a window: the semaphores have to be used up */
            pthread_mutex_lock(&c->l); if (no) p->st = FREE; else { p->st = WAITS; p->submitted = 1; p->came = now(); p->gap = c->st.came ? p->came - c->st.came : 0; c->st.came = p->came; c->line[c->nline++] = i->pImageIndices[k]; r = c->other ? VK_SUBOPTIMAL_KHR : VK_SUCCESS; } pthread_cond_broadcast(&c->c); pthread_mutex_unlock(&c->l); }
    next: if (i->pResults) i->pResults[k] = r; if (r < 0 ? all >= 0 : r > 0 && !all) all = r;
    }
    return all;
}
static VkResult GetDeviceGroupSurfacePresentModesKHR(VkDevice h, VkSurfaceKHR s, VkDeviceGroupPresentModeFlagsKHR *o) { if (!surf_of(s)) return dev_of(h)->GetDeviceGroupSurfacePresentModesKHR(h, s, o); *o = VK_DEVICE_GROUP_PRESENT_MODE_LOCAL_BIT_KHR; return VK_SUCCESS; }
static VkResult SetDebugUtilsObjectNameEXT(VkDevice h, const VkDebugUtilsObjectNameInfoEXT *i) { if (i->objectType == VK_OBJECT_TYPE_SURFACE_KHR || i->objectType == VK_OBJECT_TYPE_SWAPCHAIN_KHR) return VK_SUCCESS; return dev_of(h)->SetDebugUtilsObjectNameEXT(h, i); }      /* the driver does not know ours */

/* ---- queues: the one that acquire() uses is the program's too ---- */
static void queue_seen(Dev *d, VkQueue q, uint32_t fam) { int k; if (!q) return; pthread_mutex_lock(&big); for (k = 0; k < d->nq && d->qs[k].q != q; k++); if (k == d->nq && k < 64) d->qs[k].q = q, d->qs[k].fam = fam, d->nq++; pthread_mutex_unlock(&big); }
static void GetDeviceQueue(VkDevice h, uint32_t fam, uint32_t n, VkQueue *o) { Dev *d = dev_of(h); d->GetDeviceQueue(h, fam, n, o); queue_seen(d, *o, fam); }
static void GetDeviceQueue2(VkDevice h, const VkDeviceQueueInfo2 *i, VkQueue *o) { Dev *d = dev_of(h); d->GetDeviceQueue2(h, i, o); queue_seen(d, *o, i->queueFamilyIndex); }
#define ALONE(d, q_, call) ({ VkResult r_; int l_ = !(q_) || (q_) == (d)->q; if (l_) pthread_mutex_lock(&(d)->ql); r_ = call; if (l_) pthread_mutex_unlock(&(d)->ql); r_; })
static VkResult QueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence f) { Dev *d = dev_of(q); return ALONE(d, q, d->QueueSubmit(q, n, s, f)); }
static VkResult QueueSubmit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *s, VkFence f) { Dev *d = dev_of(q); return ALONE(d, q, d->QueueSubmit2(q, n, s, f)); }
static VkResult QueueSubmit2KHR(VkQueue q, uint32_t n, const VkSubmitInfo2 *s, VkFence f) { Dev *d = dev_of(q); return ALONE(d, q, d->QueueSubmit2KHR(q, n, s, f)); }
static VkResult QueueBindSparse(VkQueue q, uint32_t n, const VkBindSparseInfo *s, VkFence f) { Dev *d = dev_of(q); return ALONE(d, q, d->QueueBindSparse(q, n, s, f)); }
static VkResult QueueWaitIdle(VkQueue q) { Dev *d = dev_of(q); return ALONE(d, q, d->QueueWaitIdle(q)); }
static VkResult DeviceWaitIdle(VkDevice h) { Dev *d = dev_of(h); return ALONE(d, (VkQueue)0, d->DeviceWaitIdle(h)); }

/* ---- the beginning and the end ---- */
static VkResult CreateInstance(const VkInstanceCreateInfo *i, const VkAllocationCallbacks *a, VkInstance *o) {
    VkLayerInstanceCreateInfo *l = (void *)i->pNext; PFN_vkGetInstanceProcAddr g; Inst *in; VkResult r; const char *e; while (l && !(l->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO)) l = (void *)l->pNext; if (!l) return VK_ERROR_INITIALIZATION_FAILED;
    g = l->u.pLayerInfo->pfnNextGetInstanceProcAddr; l->u.pLayerInfo = l->u.pLayerInfo->pNext; if ((r = ((PFN_vkCreateInstance)g(0, "vkCreateInstance"))(i, a, o))) return r; if (!(in = calloc(1, sizeof *in))) return VK_ERROR_OUT_OF_HOST_MEMORY;
    in->key = KEY(*o); in->h = *o; in->gipa = g; in->api = i->pApplicationInfo && i->pApplicationInfo->apiVersion ? i->pApplicationInfo->apiVersion : VK_API_VERSION_1_0;
#define IGET(n) in->n = (PFN_vk##n)g(*o, "vk" #n);
    IFN(IGET)
    if ((e = getenv("SILDEN_PICTURES_HZ")) && atoi(e) >= 10 && atoi(e) <= 1000) hz = atoi(e); say = getenv("SILDEN_PICTURES_SAY") != 0; if ((e = getenv("SILDEN_PICTURES_HOW"))) { if (!strcmp(e, "copy")) nostraight = 1; if (!strcmp(e, "plain")) plain = nostraight = 1; }
    ADD(insts, in); return VK_SUCCESS;
}
static void DestroyInstance(VkInstance h, const VkAllocationCallbacks *a) { Inst *in; if (!h) return; in = inst_of(h); in->DestroyInstance(h, a); DEL(Inst, insts, in); free(in); }
static VkResult CreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo *i, const VkAllocationCallbacks *a, VkDevice *o) {
    Inst *in = inst_of(p); VkLayerDeviceCreateInfo *l = (void *)i->pNext, *x = (void *)i->pNext; PFN_vkGetInstanceProcAddr g; PFN_vkGetDeviceProcAddr gd; PFN_vkCreateDevice make; VkDeviceCreateInfo n = *i; const char **names = 0; Dev *d; VkResult r; uint32_t k, m = 0; int host = 0, has = 0; VkExtensionProperties *e = 0; VkPhysicalDeviceProperties pr;
    while (l && !(l->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO)) l = (void *)l->pNext; while (x && !(x->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && x->function == VK_LOADER_DATA_CALLBACK)) x = (void *)x->pNext; if (!l || !x) return VK_ERROR_INITIALIZATION_FAILED;
    g = l->u.pLayerInfo->pfnNextGetInstanceProcAddr; gd = l->u.pLayerInfo->pfnNextGetDeviceProcAddr; l->u.pLayerInfo = l->u.pLayerInfo->pNext; make = (PFN_vkCreateDevice)g(in->h, "vkCreateDevice"); in->GetPhysicalDeviceProperties(p, &pr);
    if (!nostraight && in->api >= VK_API_VERSION_1_1 && pr.apiVersion >= VK_API_VERSION_1_1 && !in->EnumerateDeviceExtensionProperties(p, 0, &m, 0) && (e = calloc(m + 1, sizeof *e)) && in->EnumerateDeviceExtensionProperties(p, 0, &m, e) >= 0) for (k = 0; k < m; k++) if (!strcmp(e[k].extensionName, "VK_EXT_external_memory_host")) host = 1;
    free(e); for (k = 0; k < i->enabledExtensionCount; k++) if (!strcmp(i->ppEnabledExtensionNames[k], "VK_EXT_external_memory_host")) has = 1;
    if (host && !has && (names = calloc(i->enabledExtensionCount + 1, sizeof *names))) { memcpy(names, i->ppEnabledExtensionNames, i->enabledExtensionCount * sizeof *names); names[i->enabledExtensionCount] = "VK_EXT_external_memory_host"; n.ppEnabledExtensionNames = names; n.enabledExtensionCount++; }
    r = make(p, &n, a, o); free(names); if (r) return r; if (!(d = calloc(1, sizeof *d))) return VK_ERROR_OUT_OF_HOST_MEMORY; d->key = KEY(*o); d->h = *o; d->phys = p; d->in = in; d->gdpa = gd; d->own = x->u.pfnSetDeviceLoaderData; pthread_mutex_init(&d->ql, 0); in->GetPhysicalDeviceMemoryProperties(p, &d->mem);
#define DGET(n) d->n = (PFN_vk##n)gd(*o, "vk" #n);
    DFN(DGET)
    d->host = (host || has) && d->GetMemoryHostPointerPropertiesEXT; for (k = 0; k < i->queueCreateInfoCount; k++) if (!i->pQueueCreateInfos[k].flags) { d->GetDeviceQueue(*o, i->pQueueCreateInfos[k].queueFamilyIndex, 0, &d->q); d->own(*o, d->q); queue_seen(d, d->q, i->pQueueCreateInfos[k].queueFamilyIndex); break; }
    ADD(devs, d); return VK_SUCCESS;
}
static void DestroyDevice(VkDevice h, const VkAllocationCallbacks *a) { Dev *d; if (!h) return; d = dev_of(h); d->DestroyDevice(h, a); DEL(Dev, devs, d); free(d); }

static PFN_vkVoidFunction GetDeviceProcAddr(VkDevice h, const char *n);
#define ENTRY(n) { "vk" #n, (PFN_vkVoidFunction)n },
typedef struct { const char *name; PFN_vkVoidFunction f; } Entry;
static const Entry of_dev[] = { ENTRY(GetDeviceProcAddr) ENTRY(DestroyDevice) ENTRY(GetDeviceQueue) ENTRY(GetDeviceQueue2) ENTRY(QueueSubmit) ENTRY(QueueSubmit2) ENTRY(QueueSubmit2KHR) ENTRY(QueueBindSparse) ENTRY(QueueWaitIdle) ENTRY(DeviceWaitIdle) ENTRY(CreateSwapchainKHR) ENTRY(DestroySwapchainKHR)
    ENTRY(GetSwapchainImagesKHR) ENTRY(AcquireNextImageKHR) ENTRY(AcquireNextImage2KHR) ENTRY(QueuePresentKHR) ENTRY(GetDeviceGroupSurfacePresentModesKHR) ENTRY(SetDebugUtilsObjectNameEXT) { 0, 0 } };
static const Entry of_say[] = { ENTRY(AllocateMemory) ENTRY(CreateGraphicsPipelines) ENTRY(CreateComputePipelines) { 0, 0 } };      /* only to measure */
static const Entry of_inst[] = { ENTRY(CreateInstance) ENTRY(DestroyInstance) ENTRY(CreateDevice) ENTRY(EnumerateDeviceExtensionProperties) ENTRY(CreateXlibSurfaceKHR) ENTRY(CreateXcbSurfaceKHR) ENTRY(DestroySurfaceKHR) ENTRY(GetPhysicalDeviceXlibPresentationSupportKHR) ENTRY(GetPhysicalDeviceXcbPresentationSupportKHR)
    ENTRY(GetPhysicalDeviceSurfaceSupportKHR) ENTRY(GetPhysicalDeviceSurfaceCapabilitiesKHR) ENTRY(GetPhysicalDeviceSurfaceFormatsKHR) ENTRY(GetPhysicalDeviceSurfacePresentModesKHR) ENTRY(GetPhysicalDeviceSurfaceCapabilities2KHR) ENTRY(GetPhysicalDeviceSurfaceFormats2KHR) ENTRY(GetPhysicalDevicePresentRectanglesKHR) { 0, 0 } };
static PFN_vkVoidFunction look(const Entry *e, const char *n) { for (; e->name; e++) if (!strcmp(e->name, n)) return e->f; return 0; }
static PFN_vkVoidFunction GetDeviceProcAddr(VkDevice h, const char *n) { Dev *d = dev_of(h); PFN_vkVoidFunction f = look(of_dev, n), down; if (!d) return 0; if (!f && say) f = look(of_say, n); down = d->gdpa(h, n); return down && f ? f : down; }      /* what the driver lacks is not there with us either */
static PFN_vkVoidFunction GetInstanceProcAddr(VkInstance h, const char *n) {              /* static, as everything here: a program may bring functions with the same names */
    PFN_vkVoidFunction f = look(of_inst, n), down; Inst *in; if (!strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)GetInstanceProcAddr; if (!f) f = look(of_dev, n); if (!h || !(in = inst_of(h))) return f;      /* not known: the loader asks for vkCreateInstance with something of its own */
    down = in->gipa(h, n); return down && f ? f : down;
}
OUT VkResult vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) { if (v->loaderLayerInterfaceVersion > 2) v->loaderLayerInterfaceVersion = 2; v->pfnGetInstanceProcAddr = GetInstanceProcAddr; v->pfnGetDeviceProcAddr = GetDeviceProcAddr; v->pfnGetPhysicalDeviceProcAddr = 0; return VK_SUCCESS; }
