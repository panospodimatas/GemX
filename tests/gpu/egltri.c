/* egltri - the NetBSD edition's N12: GL ES on the machine's GPU without a window (EGL's surfaceless platform):
 * the renderer Mesa chose, a red triangle drawn into a framebuffer object and read back, and the
 * time of 100 frames.  What GPUINFO's rungs were on the bare-metal edition, as one program for the gates.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   egltri [W H]        exit 0: drawn and read back as expected
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static GLuint shader(GLenum kind, const char *src)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        printf("egltri: shader: %s\n", log);
        exit(5);
    }
    return s;
}

int main(int argc, char **argv)
{
    int w = argc > 2 ? atoi(argv[1]) : 256, h = argc > 2 ? atoi(argv[2]) : 256;
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay dpy = gpd ? gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL) : EGL_NO_DISPLAY;
    EGLint major, minor;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &major, &minor)) {
        printf("egltri: no EGL display (0x%x)\n", eglGetError());
        return 1;
    }
    printf("EGL %d.%d, %s\n", major, minor, eglQueryString(dpy, EGL_VENDOR));
    eglBindAPI(EGL_OPENGL_ES_API);
    static const EGLint cattr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, cattr);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
        printf("egltri: no GL ES context (0x%x)\n", eglGetError());
        return 2;
    }
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    printf("GL_VERSION %s\nGL_RENDERER %s\n", glGetString(GL_VERSION), renderer);
    GLuint fbo, rb;
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8_OES, w, h);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        printf("egltri: framebuffer incomplete\n");
        return 3;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER,
                                "attribute vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }"));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER,
                                "precision mediump float; void main() { gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }"));
    glBindAttribLocation(prog, 0, "p");
    glLinkProgram(prog);
    glUseProgram(prog);
    static const GLfloat tri[] = { -1, -1, 1, -1, 0, 1 };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
    glEnableVertexAttribArray(0);
    glViewport(0, 0, w, h);
    double t0 = now();
    for (int i = 0; i < 100; i++) {
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glFinish();
    double t1 = now();
    unsigned char *px = malloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    long red = 0, blue = 0;
    for (long i = 0; i < (long)w * h; i++) {
        if (px[i * 4] > 200 && px[i * 4 + 2] < 50)
            red++;
        else if (px[i * 4 + 2] > 200 && px[i * 4] < 50)
            blue++;
    }
    printf("%ldx%d: %ld red, %ld blue pixels; 100 frames in %.2f ms\n", (long)w, h, red, blue, (t1 - t0) * 1000);
    int ok = red > (long)w * h / 3 && blue > (long)w * h / 3;
    printf("egltri: %s\n", ok ? "PASS" : "FAIL");
    eglTerminate(dpy);
    return ok ? 0 : 4;
}
