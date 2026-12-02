/* MGLRenderer+Framebuffer.h — fb-domain renderer category (MGLRenderer+Framebuffer.m). Owned by agent 'fb'. */
#ifndef MGLRenderer_Framebuffer_h
#define MGLRenderer_Framebuffer_h

#import "MGLRenderer_Private.h"
#include "mgl_ext_fb.h"

@interface MGLRenderer (Framebuffer)
- (void) bindExtFramebufferFuncsToGLMContext: (GLMContext) glm_ctx;
/* render pass for the bound draw framebuffer -> _renderPassDescriptor (called by -newRenderEncoder) */
- (bool) fbBuildRenderPassDescriptor;
/* r180: whether the bound draw framebuffer has anything a render pass could
 * target (an attachment-less framebuffer has not) */
- (bool) fbHasRenderTargets;
/* attachment pixel formats + raster sample count matching that render pass (called by -generatePipelineDescriptor) */
- (void) fbApplyPipelineFormats: (MTLRenderPipelineDescriptor *) desc;
/* default framebuffer creation + initial viewport/scissor (called once at renderer creation) */
- (void) fbInitDefaultFramebuffer;
- (id<MTLTexture>) fbEnsureDefaultFramebuffer;
- (void) fbDefaultSizeW: (GLuint *) w h: (GLuint *) h;
- (void) fbClear: (const MGLFBClearRequest *) req;
/* r184: -fbFlushPendingClear / -fbCB are declared in MGLRenderer_Private.h (every
 * renderer file starts GPU work through -fbCB) */
- (int)  fbRead: (const MGLFBReadRequest *) req;
- (void) fbBlit: (const MGLFBBlitRequest *) req;
- (void) fbSwapBuffers;
- (void) fbFlush: (bool) finish;
- (bool) fbRenderbufferStorage: (MGLRenderbufferEx *) rb;
- (bool) fbSamplePosition: (GLuint) samples index: (GLuint) index out: (GLfloat *) xy;
- (GLuint) fbRoundSamples: (GLuint) samples;
/* compat s36: snap an RGBA16F RGB9_E5 renderbuffer backing onto the 5-9-9-9
 * lattice before it is used as a read/copy-out source (MGLRenderer+TextureData.m
 * texdataReadSource calls this too) */
- (void) fbQuantizeRGB9E5: (id<MTLTexture>) tex;
@end

#endif
