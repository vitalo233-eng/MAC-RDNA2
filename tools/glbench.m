/* SPDX-License-Identifier: MIT */
/*
 * glbench.m - OpenGL 4.1 Core Profile 3D FBO, Depth/Stencil, MSAA 4x, and
 * 16-layer rotated texture blend verifier & benchmark for AMD Radeon 680M.
 */
#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl3.h>
#include <mach/mach_time.h>
#include <stdio.h>
#include <stdlib.h>

static double nowMs(void)
{
    static mach_timebase_info_data_t tb = {0};
    if (!tb.denom) { mach_timebase_info(&tb); }
    return (double)mach_absolute_time() * tb.numer / tb.denom / 1e6;
}

static GLuint compileShader(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        fprintf(stderr, "Shader error: %s\n", log);
        return 0;
    }
    return s;
}

static int testFboFormat(const char *label, GLenum intFmt, GLenum fmt, GLenum type, int samples)
{
    const int W = 1024, H = 1024;
    GLuint fbo = 0, col = 0, ds = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    if (samples > 1) {
        glGenRenderbuffers(1, &col);
        glBindRenderbuffer(GL_RENDERBUFFER, col);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, intFmt, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, col);
        glGenRenderbuffers(1, &ds);
        glBindRenderbuffer(GL_RENDERBUFFER, ds);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, ds);
    } else {
        glGenTextures(1, &col);
        glBindTexture(GL_TEXTURE_2D, col);
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)intFmt, W, H, 0, fmt, type, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col, 0);
        glGenRenderbuffers(1, &ds);
        glBindRenderbuffer(GL_RENDERBUFFER, ds);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, ds);
    }

    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glViewport(0, 0, W, H);
    glClearColor(0.25f, 0.50f, 0.75f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glFinish();
    GLenum err = glGetError();

    printf("  FBO %-22s (samples=%d): status=0x%x glErr=0x%x %s\n",
           label, samples, st, err,
           (st == GL_FRAMEBUFFER_COMPLETE && err == GL_NO_ERROR) ? "PASS" : "FAIL");

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (samples > 1) { glDeleteRenderbuffers(1, &col); } else { glDeleteTextures(1, &col); }
    glDeleteRenderbuffers(1, &ds);
    glDeleteFramebuffers(1, &fbo);
    return (st == GL_FRAMEBUFFER_COMPLETE && err == GL_NO_ERROR) ? 0 : 1;
}

int main(void)
{
    @autoreleasepool {
        CGLPixelFormatAttribute attrs[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFAAccelerated,
            kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
            kCGLPFADepthSize, (CGLPixelFormatAttribute)24,
            (CGLPixelFormatAttribute)0
        };
        CGLPixelFormatObj pf = NULL;
        GLint npix = 0;
        if (CGLChoosePixelFormat(attrs, &pf, &npix) != kCGLNoError || !pf) {
            fprintf(stderr, "CGLChoosePixelFormat failed\n");
            return 1;
        }
        CGLContextObj ctx = NULL;
        if (CGLCreateContext(pf, NULL, &ctx) != kCGLNoError || !ctx) {
            fprintf(stderr, "CGLCreateContext failed\n");
            return 1;
        }
        CGLDestroyPixelFormat(pf);
        CGLSetCurrentContext(ctx);

        printf("OpenGL 4.1 3D & Tiling Verifier\n");
        printf("  Renderer: %s\n", (const char *)glGetString(GL_RENDERER));
        printf("  Version : %s\n", (const char *)glGetString(GL_VERSION));

        int fails = 0;
        fails += testFboFormat("RGBA8 + D24S8",        GL_RGBA8,        GL_RGBA, GL_UNSIGNED_BYTE, 1);
        fails += testFboFormat("SRGB8_ALPHA8 + D24S8", GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 1);
        fails += testFboFormat("RGBA16F + D24S8",      GL_RGBA16F,      GL_RGBA, GL_HALF_FLOAT,    1);
        fails += testFboFormat("RGB10_A2 + D24S8",     GL_RGB10_A2,     GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, 1);
        fails += testFboFormat("RGBA8 MSAA4x + D24S8", GL_RGBA8,        GL_RGBA, GL_UNSIGNED_BYTE, 4);
        fails += testFboFormat("RGBA16F MSAA4x+D24S8", GL_RGBA16F,      GL_RGBA, GL_HALF_FLOAT,    4);

        /* 16-layer 4-tap rotated textured blend at 1920x1200 (60 frames). */
        const int W = 1920, H = 1200;
        const char *vsrc =
            "#version 410 core\n"
            "out vec2 uv;\n"
            "void main() {\n"
            "  vec2 p = vec2((gl_VertexID & 1) * 2.0 - 1.0, (gl_VertexID >> 1) * 2.0 - 1.0);\n"
            "  uv = p * 0.5 + 0.5;\n"
            "  gl_Position = vec4(p, 0.0, 1.0);\n"
            "}\n";
        const char *fsrc =
            "#version 410 core\n"
            "uniform sampler2D tex;\n"
            "in vec2 uv;\n"
            "out vec4 col;\n"
            "void main() {\n"
            "  vec2 r = vec2(uv.y, 1.0 - uv.x);\n"
            "  vec4 a = texture(tex, r);\n"
            "  vec4 b = texture(tex, fract(r + vec2(0.13, 0.29)));\n"
            "  vec4 c = texture(tex, fract(r + vec2(0.41, 0.67)));\n"
            "  vec4 d = texture(tex, fract(r + vec2(0.73, 0.19)));\n"
            "  col = vec4((a.rgb + b.rgb + c.rgb + d.rgb) * 0.25, 0.25);\n"
            "}\n";
        GLuint vs = compileShader(GL_VERTEX_SHADER, vsrc);
        GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsrc);
        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
        glUseProgram(prog);

        GLuint vao = 0; glGenVertexArrays(1, &vao); glBindVertexArray(vao);
        GLuint srcTex = 0; glGenTextures(1, &srcTex); glBindTexture(GL_TEXTURE_2D, srcTex);
        uint32_t *pix = (uint32_t *)malloc(2048u * 2048u * 4u);
        for (size_t i = 0; i < 2048u * 2048u; i++) { pix[i] = (uint32_t)(0xFF000000u | (i * 2654435761u)); }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2048, 2048, 0, GL_RGBA, GL_UNSIGNED_BYTE, pix);
        free(pix);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        GLuint fbo = 0, rt = 0;
        glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &rt); glBindTexture(GL_TEXTURE_2D, rt);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0);
        glBindTexture(GL_TEXTURE_2D, srcTex);
        glViewport(0, 0, W, H);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        const int frames = 60;
        double t0 = 0.0;
        for (int f = -5; f < frames; f++) {
            if (f == 0) { glFinish(); t0 = nowMs(); }
            for (int l = 0; l < 16; l++) { glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
        }
        glFinish();
        double dt = nowMs() - t0;
        GLenum err = glGetError();
        printf("  16-layer 4-tap rotated blend (%dx%d): %d frames in %.1f ms -> %.1f FPS (glErr=0x%x)\n",
               W, H, frames, dt, frames * 1000.0 / dt, err);
        if (err != GL_NO_ERROR) { fails++; }

        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &rt);
        glDeleteTextures(1, &srcTex);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
        CGLSetCurrentContext(NULL);
        CGLDestroyContext(ctx);
        printf("Result: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
        return fails == 0 ? 0 : 1;
    }
}
