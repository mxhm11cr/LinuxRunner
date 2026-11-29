// OpenGL 4.6 core through Zink: draw a triangle (pixels read back), capture
// its vertices with transform feedback, and sample an RGB32 texel buffer.
#include <stdio.h>
#include <string.h>
#include <X11/Xlib.h>
#include <GL/glx.h>
#include <GL/glcorearb.h>
typedef GLXContext (*CreateCtx)(Display *, GLXFBConfig, GLXContext, Bool, const int *);
#define P(T, n) T n = (T) glXGetProcAddress((const GLubyte *) #n)
int main(void) {
    Display *d = XOpenDisplay(NULL); if (!d) { puts("GL46_FAIL display"); return 1; }
    int fa[] = {GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_DOUBLEBUFFER, True, None};
    int n = 0; GLXFBConfig *fb = glXChooseFBConfig(d, DefaultScreen(d), fa, &n); if (!n) { puts("GL46_FAIL fbconfig"); return 1; }
    XVisualInfo *vi = glXGetVisualFromFBConfig(d, fb[0]);
    XSetWindowAttributes swa = {.colormap = XCreateColormap(d, RootWindow(d, vi->screen), vi->visual, AllocNone)};
    Window w = XCreateWindow(d, RootWindow(d, vi->screen), 0, 0, 64, 64, 0, vi->depth, InputOutput, vi->visual, CWColormap, &swa);
    XMapWindow(d, w);
    int ca[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 4, GLX_CONTEXT_MINOR_VERSION_ARB, 6, GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None};
    CreateCtx create = (CreateCtx) glXGetProcAddress((const GLubyte *) "glXCreateContextAttribsARB");
    GLXContext ctx = create(d, fb[0], NULL, True, ca); if (!ctx) { puts("GL46_FAIL context 4.6 core"); return 1; }
    glXMakeCurrent(d, w, ctx);
    P(PFNGLCREATESHADERPROC, glCreateShader); P(PFNGLSHADERSOURCEPROC, glShaderSource); P(PFNGLCOMPILESHADERPROC, glCompileShader);
    P(PFNGLCREATEPROGRAMPROC, glCreateProgram); P(PFNGLATTACHSHADERPROC, glAttachShader); P(PFNGLLINKPROGRAMPROC, glLinkProgram);
    P(PFNGLUSEPROGRAMPROC, glUseProgram); P(PFNGLGETPROGRAMIVPROC, glGetProgramiv); P(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays);
    P(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray); P(PFNGLGENBUFFERSPROC, glGenBuffers); P(PFNGLBINDBUFFERPROC, glBindBuffer);
    P(PFNGLBUFFERDATAPROC, glBufferData); P(PFNGLBINDBUFFERBASEPROC, glBindBufferBase); P(PFNGLTRANSFORMFEEDBACKVARYINGSPROC, glTransformFeedbackVaryings);
    P(PFNGLBEGINTRANSFORMFEEDBACKPROC, glBeginTransformFeedback); P(PFNGLENDTRANSFORMFEEDBACKPROC, glEndTransformFeedback);
    P(PFNGLGETBUFFERSUBDATAPROC, glGetBufferSubData); P(PFNGLTEXBUFFERPROC, glTexBuffer); P(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
    printf("GL46 renderer=\"%s\" version=\"%s\"\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    const char *vs = "#version 460 core\n"
        "uniform samplerBuffer tb;\n out vec3 captured; out vec3 color;\n"
        "void main() { vec2 p[3] = vec2[](vec2(-1,-1), vec2(3,-1), vec2(-1,3));\n"
        "  gl_Position = vec4(p[gl_VertexID], 0, 1); captured = vec3(gl_VertexID, 2 * gl_VertexID, 7);\n"
        "  color = texelFetch(tb, gl_VertexID).xyz; }\n";
    const char *fs = "#version 460 core\n in vec3 color; out vec4 o; void main() { o = vec4(color, 1); }\n";
    GLuint s1 = glCreateShader(GL_VERTEX_SHADER), s2 = glCreateShader(GL_FRAGMENT_SHADER), prog = glCreateProgram();
    glShaderSource(s1, 1, &vs, NULL); glCompileShader(s1); glShaderSource(s2, 1, &fs, NULL); glCompileShader(s2);
    char log[512] = ""; glGetShaderInfoLog(s1, sizeof log, NULL, log); if (log[0]) printf("VS log: %s\n", log);
    glAttachShader(prog, s1); glAttachShader(prog, s2);
    const char *vary[] = {"captured"}; glTransformFeedbackVaryings(prog, 1, vary, GL_INTERLEAVED_ATTRIBS);
    glLinkProgram(prog); GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) { puts("GL46_FAIL link"); return 1; }
    glUseProgram(prog);
    GLuint vao, tbo, tex, xfb; glGenVertexArrays(1, &vao); glBindVertexArray(vao);
    float rgb[9] = {0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f};   /* green at every vertex */
    glGenBuffers(1, &tbo); glBindBuffer(GL_TEXTURE_BUFFER, tbo); glBufferData(GL_TEXTURE_BUFFER, sizeof rgb, rgb, GL_STATIC_DRAW);
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_BUFFER, tex); glTexBuffer(GL_TEXTURE_BUFFER, GL_RGB32F, tbo);
    glGenBuffers(1, &xfb); glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, xfb); glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, 36, NULL, GL_STATIC_READ);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, xfb);
    glViewport(0, 0, 64, 64); glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glBeginTransformFeedback(GL_TRIANGLES); glDrawArrays(GL_TRIANGLES, 0, 3); glEndTransformFeedback();
    unsigned char px[4] = {0}; glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    float cap[9] = {0}; glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, sizeof cap, cap);
    GLenum err = glGetError();
    printf("GL46 pixel=%u,%u,%u,%u captured=%g,%g,%g %g,%g,%g %g,%g,%g glerror=%#x\n", px[0], px[1], px[2], px[3], cap[0], cap[1], cap[2], cap[3], cap[4], cap[5], cap[6], cap[7], cap[8], err);
    int pass = px[0] < 8 && px[1] > 247 && px[2] < 8 && cap[0] == 0 && cap[3] == 1 && cap[4] == 2 && cap[6] == 2 && cap[8] == 7 && err == 0;
    puts(pass ? "GL46_CHECK_PASS" : "GL46_CHECK_FAIL");
    return !pass;
}
