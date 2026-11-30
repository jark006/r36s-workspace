#ifndef R36S_RENDER_TARGET_H
#define R36S_RENDER_TARGET_H

namespace r36s {

/* Shared by the 3D pass and the 2D compositor. */
struct RenderTarget {
    PFNGLDELETEFRAMEBUFFERSPROC delete_framebuffers;
    PFNGLDELETERENDERBUFFERSPROC delete_renderbuffers;
    PFNGLDELETETEXTURESPROC delete_textures;
    GLuint framebuffer;
    GLuint color;
    GLuint depth;
    int width;
    int height;
};

} // namespace r36s

#endif
