/* r184: a whole-target glClear becomes the next render pass's load action instead of a
 * pass of its own (an empty clear pass makes a tile GPU store every cleared target and
 * the next pass load it back).
 *   fold      colour + depth cleared by two glClear calls, then a draw: no clear pass of
 *             its own (mgl_fb_clear_passes unchanged), one fold, and the right pixels
 *             (the clear colour where nothing drew, depth tested against the clear depth)
 *   readback  clear then glReadPixels with no draw: the clear is encoded and read back
 *   other fbo clear A, draw into B, read A: A is cleared, B drawn
 *   scissor   whole clear, scissored clear, draw: all three in order
 *   upload    clear, glTexSubImage2D into the attachment, read: the upload wins in its
 *             region (the clear is ordered before it)
 *   blit      clear, glBlitFramebuffer out of it: the copy sees the clear
 *   fence     clear, glFenceSync + glClientWaitSync, read: cleared
 * MGL_FB_DEFER_CLEAR=0 restores the pre-r184 encoding: "fold" fails its pass count
 * (the fail-first check), every pixel check still passes. */
#include "mgl_test.h"
#include <stdint.h>

extern uint64_t mgl_fb_clear_deferred, mgl_fb_clear_folded, mgl_fb_clear_passes;

#define W 32

static const char *vs =
    "#version 450\nlayout(location=0) in vec2 p;\nlayout(location=0) uniform vec4 rect;\n"
    "layout(location=1) uniform float z;\n"
    "void main(){ gl_Position = vec4(rect.xy + p * rect.zw, z, 1.0); }\n";
static const char *fs =
    "#version 450\nlayout(location=2) uniform vec4 c;\nout vec4 o;\nvoid main(){ o = c; }\n";

static GLuint prog, vao;

/* a rectangle in NDC (x, y, w, h) at depth z, colour c */
static void rect(float x, float y, float w, float h, float z, float r, float g, float b)
{
    glUseProgram(prog);
    glUniform4f(0, x, y, w, h);
    glUniform1f(1, z);
    glUniform4f(2, r, g, b, 1.0f);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static GLuint mkfbo(GLuint *ct)
{
    GLuint fbo, ds;
    glGenTextures(1, ct); glBindTexture(GL_TEXTURE_2D, *ct); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, W);
    glGenRenderbuffers(1, &ds); glBindRenderbuffer(GL_RENDERBUFFER, ds);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, W);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *ct, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, ds);
    EXPECT_TRUE(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    return fbo;
}

static GLuint fboA, fboB, texA, texB;

static void px(GLuint fbo, int x, int y, int r, int g, int b, const char *what)
{
    GLubyte p[4];
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    mgl_test_checks++;
    if (abs(p[0] - r) > 2 || abs(p[1] - g) > 2 || abs(p[2] - b) > 2)
    {
        mgl_test_failures++;
        printf("  [%s] (%d,%d) = %d %d %d, expected %d %d %d\n", what, x, y, p[0], p[1], p[2], r, g, b);
    }
}

TEST(fold)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
    /* settle: anything pending from setup is encoded */
    glFinish();
    uint64_t d0 = mgl_fb_clear_deferred, f0 = mgl_fb_clear_folded, p0 = mgl_fb_clear_passes;

    glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glClearDepth(0.75); glClear(GL_DEPTH_BUFFER_BIT);
    rect(-1, -1, 1, 2, 0.0f, 0, 1, 0);        /* left half, z 0.5 in window: passes LESS 0.75 */
    rect(0, -1, 1, 2, 0.9f, 0, 0, 1);         /* right half, z 0.95: fails LESS 0.75 */
    uint64_t d1 = mgl_fb_clear_deferred, f1 = mgl_fb_clear_folded, p1 = mgl_fb_clear_passes;
    glFinish();

    printf("  [fold] deferred +%llu folded +%llu clear passes +%llu\n",
           (unsigned long long)(d1 - d0), (unsigned long long)(f1 - f0), (unsigned long long)(p1 - p0));
    EXPECT_EQ_INT(d1 - d0, 2);
    EXPECT_EQ_INT(f1 - f0, 1);
    EXPECT_EQ_INT(p1 - p0, 0);
    px(fboA, 4, 16, 0, 255, 0, "fold: drawn");
    px(fboA, 28, 16, 255, 0, 0, "fold: depth-rejected keeps the clear");
    glDisable(GL_DEPTH_TEST);
    EXPECT_NO_GL_ERROR();
}

TEST(readback)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(0, 0, 1, 1); glClear(GL_COLOR_BUFFER_BIT);
    px(fboA, 10, 10, 0, 0, 255, "readback");
    EXPECT_NO_GL_ERROR();
}

TEST(other_fbo)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(1, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, fboB);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    rect(-1, -1, 2, 2, 0.0f, 0, 1, 1);
    px(fboA, 5, 5, 255, 255, 0, "other fbo: A cleared");
    px(fboB, 5, 5, 0, 255, 255, "other fbo: B drawn");
    EXPECT_NO_GL_ERROR();
}

TEST(scissor)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST); glScissor(0, 0, 16, 32);
    glClearColor(0, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    rect(-1, -1, 2, 1, 0.0f, 0, 0, 1);         /* bottom half */
    px(fboA, 4, 28, 0, 255, 0, "scissor: scissored clear");
    px(fboA, 28, 28, 255, 0, 0, "scissor: whole clear");
    px(fboA, 28, 4, 0, 0, 255, "scissor: draw");
    EXPECT_NO_GL_ERROR();
}

TEST(upload)
{
    static GLubyte white[8 * 8 * 4];
    memset(white, 255, sizeof white);
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(1, 0, 1, 1); glClear(GL_COLOR_BUFFER_BIT);
    glBindTexture(GL_TEXTURE_2D, texA);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, white);
    px(fboA, 2, 2, 255, 255, 255, "upload: after the clear");
    px(fboA, 20, 20, 255, 0, 255, "upload: cleared elsewhere");
    EXPECT_NO_GL_ERROR();
}

TEST(blit)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(0, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fboA);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboB);
    glBlitFramebuffer(0, 0, W, W, 0, 0, W, W, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    px(fboB, 7, 7, 0, 255, 0, "blit: copy sees the clear");
    EXPECT_NO_GL_ERROR();
}

TEST(fence)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fboA);
    glClearColor(0.5f, 0.5f, 0.5f, 1); glClear(GL_COLOR_BUFFER_BIT);
    GLsync s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    GLenum r = glClientWaitSync(s, GL_SYNC_FLUSH_COMMANDS_BIT, 2000000000ull);
    EXPECT_TRUE(r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED);
    glDeleteSync(s);
    px(fboA, 9, 9, 128, 128, 128, "fence");
    EXPECT_NO_GL_ERROR();
}

int main(void)
{
    fboB = mkfbo(&texB);
    fboA = mkfbo(&texA);
    glViewport(0, 0, W, W);
    float q[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    GLuint vbo;
    glGenVertexArrays(1, &vao); glBindVertexArray(vao);
    glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0); glEnableVertexAttribArray(0);
    prog = mgl_make_program(vs, fs);
    EXPECT_TRUE(prog != 0);

    RUN(fold);
    RUN(readback);
    RUN(other_fbo);
    RUN(scissor);
    RUN(upload);
    RUN(blit);
    RUN(fence);
    return mgl_test_summary();
}
