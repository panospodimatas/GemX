/* glwin - the NetBSD edition's N12: GL ES in a GEM window -- Mesa's gemx EGL platform, a window surface whose
 * native window is the window's handle; a lit cube turning, the window moved, sized and closed as
 * any.  The gl0 gate's program and the Mac mini's demonstration.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   glwin [FRAMES [W H]]   FRAMES drawn (0: until closed), then the time a frame took; exit 0 drawn
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include "aes.h"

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
        printf("glwin: shader: %s\n", log);
        exit(5);
    }
    return s;
}

/* a cube's 36 vertices: position and normal */
static void cube(GLfloat *v)
{
    static const int faces[6][4][3] = {
        {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}}, {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}},
        {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}}, {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}},
        {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}}, {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}}};
    static const int normals[6][3] = {{0,0,1},{0,0,-1},{-1,0,0},{1,0,0},{0,1,0},{0,-1,0}};
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    for (int f = 0; f < 6; f++)
        for (int k = 0; k < 6; k++) {
            const int *p = faces[f][order[k]];
            for (int c = 0; c < 3; c++) {
                *v++ = (GLfloat)p[c] * 0.6f;
            }
            for (int c = 0; c < 3; c++)
                *v++ = (GLfloat)normals[f][c];
        }
}

/* a rotation about x then y, and a perspective, as one column-major matrix; the rotation alone for normals */
static void matrices(float t, float aspect, GLfloat *mvp, GLfloat *rot)
{
    float a = t, b = t * 0.7f, ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
    float r[16] = { cb, sa * sb, -ca * sb, 0,  0, ca, sa, 0,  sb, -sa * cb, ca * cb, 0,  0, 0, 0, 1 };
    float f = 1.0f / tanf(0.5f), n = 1.0f, fa = 10.0f;
    float p[16] = { f / aspect, 0, 0, 0,  0, f, 0, 0,  0, 0, (fa + n) / (n - fa), -1,  0, 0, 2 * fa * n / (n - fa), 0 };
    r[14] = -3.0f;                          /* moved back from the eye */
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            float s = 0;
            for (int k = 0; k < 4; k++)
                s += p[k * 4 + rr] * r[c * 4 + k];
            mvp[c * 4 + rr] = s;
        }
    for (int i = 0; i < 16; i++)
        rot[i] = r[i];
    rot[14] = 0;
}

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 0, w = argc > 3 ? atoi(argv[2]) : 480, h = argc > 3 ? atoi(argv[3]) : 360;
    if (appl_init() < 0) {
        printf("glwin: no GEM\n");
        return 1;
    }
    short kind = NAME | CLOSER | MOVER | SIZER | FULLER, x, y, ww, wh;
    wind_calc(WC_BORDER, kind, 120, 80, (short)w, (short)h, &x, &y, &ww, &wh);
    short win = wind_create(kind, x, y, ww, wh);
    if (win <= 0) {
        printf("glwin: no window\n");
        return 1;
    }
    wind_set_str(win, WF_NAME, " GL in a GEM window ");
    wind_open(win, x, y, ww, wh);

    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major, minor, n;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &major, &minor)) {
        printf("glwin: no EGL (0x%x)\n", eglGetError());
        return 2;
    }
    static const EGLint cattrs[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                     EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16,
                                     EGL_NONE };
    EGLConfig conf;
    if (!eglChooseConfig(dpy, cattrs, &conf, 1, &n) || n < 1) {
        printf("glwin: no window config (0x%x)\n", eglGetError());
        return 2;
    }
    EGLSurface surf = eglCreateWindowSurface(dpy, conf, (EGLNativeWindowType)win, NULL);
    eglBindAPI(EGL_OPENGL_ES_API);
    static const EGLint ctxa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, ctxa);
    if (surf == EGL_NO_SURFACE || ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx)) {
        printf("glwin: no window surface or context (0x%x)\n", eglGetError());
        return 3;
    }
    printf("glwin: EGL %d.%d, %s, window %d\n", major, minor, glGetString(GL_RENDERER), win);
    fflush(stdout);

    GLuint prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER,
        "uniform mat4 mvp, rot; attribute vec3 pos, nrm; varying float light;\n"
        "void main() { gl_Position = mvp * vec4(pos, 1.0);\n"
        "  light = 0.25 + 0.75 * max(dot((rot * vec4(nrm, 0.0)).xyz, normalize(vec3(0.4, 0.6, 1.0))), 0.0); }"));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER,
        "precision mediump float; varying float light;\n"
        "void main() { gl_FragColor = vec4(vec3(0.2, 0.55, 0.9) * light, 1.0); }"));
    glBindAttribLocation(prog, 0, "pos");
    glBindAttribLocation(prog, 1, "nrm");
    glLinkProgram(prog);
    glUseProgram(prog);
    GLint umvp = glGetUniformLocation(prog, "mvp"), urot = glGetUniformLocation(prog, "rot");
    static GLfloat verts[36 * 6];
    cube(verts);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), verts);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), verts + 3);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnable(GL_DEPTH_TEST);

    double t0 = now();
    int done = 0, quit = 0;
    while (!quit && (frames == 0 || done < frames)) {
        short msg[8], mx, my, bt, ks, key, cl;
        int ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 0, &mx, &my, &bt, &ks,
                            &key, &cl);
        if (ev & MU_MESAG) {
            switch (msg[0]) {
            case WM_CLOSED:
                quit = 1;
                break;
            case WM_TOPPED:
                wind_set(msg[3], WF_TOP, 0, 0, 0, 0);
                break;
            case WM_MOVED:
            case WM_SIZED:
                wind_set(msg[3], WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
                break;
            case WM_FULLED: {
                short fx, fy, fw, fh;
                wind_get(msg[3], WF_FULLXYWH, &fx, &fy, &fw, &fh);
                wind_set(msg[3], WF_CURRXYWH, fx, fy, fw, fh);
                break;
            }
            }
        }
        EGLint sw, sh;
        eglQuerySurface(dpy, surf, EGL_WIDTH, &sw);
        eglQuerySurface(dpy, surf, EGL_HEIGHT, &sh);
        glViewport(0, 0, sw, sh);
        GLfloat mvp[16], rot[16];
        matrices((float)(now() - t0), sh > 0 ? (float)sw / (float)sh : 1.0f, mvp, rot);
        glUniformMatrix4fv(umvp, 1, GL_FALSE, mvp);
        glUniformMatrix4fv(urot, 1, GL_FALSE, rot);
        glClearColor(0.08f, 0.1f, 0.14f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        eglSwapBuffers(dpy, surf);
        done++;
    }
    double t = now() - t0;
    printf("glwin: %d frames in %.0f ms, %.2f ms a frame (%.0f a second)\n", done, t * 1000, t * 1000 / done,
           done / t);
    fflush(stdout);
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy, surf);
    eglTerminate(dpy);
    wind_close(win);
    wind_delete(win);
    appl_exit();
    return 0;
}
