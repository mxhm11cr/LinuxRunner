// Mesa/Metal bridge regressions found with Blender's viewport (Nov 2026).
// Run under the bridge (LD_PRELOAD=liblinuxrunner-mesa-metal.so,
// LR_MESA_METAL_MODE=replace, LR_MESA_METAL_RESIDENT=1). Each case checks the
// pixel result *and* that the draw was committed to Metal, not Mesa:
//   1. instanced draw with more than 64 instances (Blender UI widget batches);
//   2. usampler2D texelFetch of an R16UI render target (object-ID outlines);
//   3. a uniform block with more than LR_GL_MAX_BLOCK_MEMBERS reflected members
//      (an array of structs, like Blender's object-matrix block);
//   4. a geometry-shader program (lines widened to triangle strips, outputs in an
//      interface block with flat and noperspective members, like Blender's wire
//      overlays): captured by transform feedback, drawn on Metal;
//   5. two contexts of one share group on one thread: B samples a texture A
//      rendered on Metal (published on demand, not at make-current);
//   6. a point sized by the vertex shader (GL_PROGRAM_POINT_SIZE), coloured
//      from gl_PointCoord (upper-left origin);
//   7. glCopyImageSubData from a Metal-rendered texture into one not on the
//      GPU yet: an exact GPU copy, then sampled.
#define _GNU_SOURCE
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glx.h>
#include <GL/glxext.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int (*statistics)(uint64_t *, uint64_t *, uint64_t *, uint64_t *, uint64_t *, uint64_t *);
static void counters(uint64_t *metal, uint64_t *mesa) {
    uint64_t verified, mismatched, submissions, ns;
    assert(statistics(metal, &verified, &mismatched, mesa, &submissions, &ns));
}

static GLuint shader(GLenum type, const char *source) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "%s\n", log); }
    assert(ok);
    return s;
}

static GLuint program3(const char *vs, const char *gs, const char *fs) {
    GLuint p = glCreateProgram(), v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs), g = gs ? shader(GL_GEOMETRY_SHADER, gs) : 0;
    glAttachShader(p, v);
    if (g) glAttachShader(p, g);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "position");
    glBindAttribLocation(p, 1, "tint");
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    assert(ok);
    glDeleteShader(v);
    glDeleteShader(f);
    if (g) glDeleteShader(g);
    return p;
}
static GLuint program(const char *vs, const char *fs) { return program3(vs, NULL, fs); }

static void expect_pixel(const char *name, unsigned r, unsigned g, unsigned b) {
    unsigned char px[4] = {0};
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    printf("%s pixel=%u,%u,%u\n", name, px[0], px[1], px[2]);
    assert(abs((int) px[0] - (int) r) <= 2 && abs((int) px[1] - (int) g) <= 2 && abs((int) px[2] - (int) b) <= 2);
}

// The case's draws must all have been committed to Metal.
static void expect_metal(const char *name, uint64_t metal0, uint64_t mesa0) {
    uint64_t metal, mesa;
    counters(&metal, &mesa);
    printf("%s metal_draws=%llu mesa_draws=%llu\n", name, (unsigned long long) (metal - metal0), (unsigned long long) (mesa - mesa0));
    assert(metal > metal0 && mesa == mesa0);
}

static const char *FULLSCREEN_VS =
    "#version 330 core\nin vec2 position;void main(){gl_Position=vec4(position,0,1);}";

int main(void) {
    setbuf(stdout, NULL);
    statistics = dlsym(RTLD_DEFAULT, "lrMesaMetalStatistics");
    assert(statistics && "run with the Mesa/Metal bridge preloaded");
    Display *d = XOpenDisplay(NULL);
    assert(d);
    int attributes[] = {GLX_X_RENDERABLE, True, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT,
                        GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_DOUBLEBUFFER, True, None};
    int n = 0;
    GLXFBConfig *configs = glXChooseFBConfig(d, DefaultScreen(d), attributes, &n);
    assert(configs && n);
    XVisualInfo *visual = glXGetVisualFromFBConfig(d, configs[0]);
    XSetWindowAttributes wa = {.colormap = XCreateColormap(d, RootWindow(d, visual->screen), visual->visual, AllocNone)};
    Window w = XCreateWindow(d, RootWindow(d, visual->screen), 0, 0, 64, 64, 0, visual->depth, InputOutput, visual->visual, CWColormap, &wa);
    XMapWindow(d, w);
    XSync(d, False);
    PFNGLXCREATECONTEXTATTRIBSARBPROC create = (PFNGLXCREATECONTEXTATTRIBSARBPROC) glXGetProcAddress((const GLubyte *) "glXCreateContextAttribsARB");
    int context_attributes[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB, 3,
                                GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None};
    GLXContext context = create(d, configs[0], NULL, True, context_attributes);
    assert(context && glXMakeCurrent(d, w, context));
    glViewport(0, 0, 64, 64);

    GLuint vao, quad;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    const float triangle[] = {-1, -1, 3, -1, -1, 3};   // covers the window
    glGenBuffers(1, &quad);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glBufferData(GL_ARRAY_BUFFER, sizeof triangle, triangle, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    uint64_t metal0, mesa0;

    // 1. 100 instances; only the last instance's per-instance tint is green.
    {
        GLuint p = program("#version 330 core\nin vec2 position;in vec4 tint;out vec4 c;void main(){c=tint;gl_Position=vec4(position,0,1);}",
                           "#version 330 core\nin vec4 c;out vec4 result;void main(){result=c;}");
        float tints[100][4];
        for (int i = 0; i < 100; i++) { tints[i][0] = i == 99 ? 0 : 1; tints[i][1] = i == 99 ? 1 : 0; tints[i][2] = 0; tints[i][3] = 1; }
        GLuint tint;
        glGenBuffers(1, &tint);
        glBindBuffer(GL_ARRAY_BUFFER, tint);
        glBufferData(GL_ARRAY_BUFFER, sizeof tints, tints, GL_STATIC_DRAW);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, 0);
        glVertexAttribDivisor(1, 1);
        glEnableVertexAttribArray(1);
        glUseProgram(p);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        counters(&metal0, &mesa0);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 3, 100);
        expect_metal("instances_100", metal0, mesa0);
        expect_pixel("instances_100", 0, 255, 0);
        glDisableVertexAttribArray(1);
        glVertexAttribDivisor(1, 0);
        glDeleteBuffers(1, &tint);
        glDeleteProgram(p);
    }

    // 2. Render 7 into an R16UI target, then texelFetch it through usampler2D.
    {
        GLuint ids, fbo;
        glGenTextures(1, &ids);
        glBindTexture(GL_TEXTURE_2D, ids);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R16UI, 64, 64, 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ids, 0);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        GLuint write = program(FULLSCREEN_VS, "#version 330 core\nout uint id;void main(){id=7u;}");
        GLuint read = program(FULLSCREEN_VS,
            "#version 330 core\nuniform usampler2D ids;out vec4 result;"
            "void main(){uint v=texelFetch(ids,ivec2(gl_FragCoord.xy),0).r;result=v==7u?vec4(0,1,0,1):vec4(1,0,0,1);}");
        counters(&metal0, &mesa0);
        glUseProgram(write);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(read);
        glUniform1i(glGetUniformLocation(read, "ids"), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ids);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        expect_metal("r16ui_sampler", metal0, mesa0);
        expect_pixel("r16ui_sampler", 0, 255, 0);
        glDeleteProgram(write);
        glDeleteProgram(read);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &ids);
    }

    // 3. 300 structs x 4 members = 1200 reflected members (> 1024).
    {
        GLuint p = program(FULLSCREEN_VS,
            "#version 330 core\nstruct Item{vec4 a,b,c,d;};layout(std140) uniform Big{Item item[300];vec4 color;};"
            "out vec4 result;void main(){result=color+item[299].d;}");
        GLuint index = glGetUniformBlockIndex(p, "Big");
        assert(index != GL_INVALID_INDEX);
        glUniformBlockBinding(p, index, 0);
        static float block[300 * 16 + 4];
        block[299 * 16 + 12 + 1] = 0.5f;          // item[299].d.y
        block[300 * 16 + 1] = 0.5f;                // color.y
        block[300 * 16 + 3] = 1.0f;                // color.w
        GLuint ubo;
        glGenBuffers(1, &ubo);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof block, block, GL_STATIC_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
        glUseProgram(p);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        counters(&metal0, &mesa0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        expect_metal("block_1200_members", metal0, mesa0);
        expect_pixel("block_1200_members", 0, 255, 0);
        glDeleteBuffers(1, &ubo);
        glDeleteProgram(p);
    }

    // 4. One line from (-1,0) to (1,0), widened by the geometry stage to the
    //    whole window; the colour arrives through an output block.
    {
        GLuint p = program3(
            "#version 330 core\nin vec2 position;uniform float tint;out vec4 vcolor;void main(){vcolor=vec4(0,tint,0,1);gl_Position=vec4(position,0,1);}",
            "#version 330 core\nlayout(lines) in;layout(triangle_strip,max_vertices=4) out;in vec4 vcolor[];"
            "out wire_iface{flat vec4 color;noperspective float edge;}wire_out;uniform float half_width;"
            "void corner(int i,float s){wire_out.color=vcolor[1];wire_out.edge=s;gl_Position=gl_in[i].gl_Position+vec4(0,s*half_width,0,0);EmitVertex();}"
            "void main(){corner(0,1.0);corner(0,-1.0);corner(1,1.0);corner(1,-1.0);EndPrimitive();}",
            "#version 330 core\nin wire_iface{flat vec4 color;noperspective float edge;}wire_in;out vec4 result;"
            "void main(){result=abs(wire_in.edge)<=1.0?wire_in.color:vec4(1,0,0,1);}");
        const float line[] = {-1, 0, 1, 0};
        GLuint buffer;
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof line, line, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        glUseProgram(p);
        glUniform1f(glGetUniformLocation(p, "tint"), 1.0f);
        glUniform1f(glGetUniformLocation(p, "half_width"), 1.0f);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        counters(&metal0, &mesa0);
        glDrawArrays(GL_LINES, 0, 2);
        expect_metal("geometry_lines_to_strips", metal0, mesa0);
        expect_pixel("geometry_lines_to_strips", 0, 255, 0);
        glDeleteBuffers(1, &buffer);
        glDeleteProgram(p);
    }

    // 5. Context A renders green into a shared texture (Metal-only after the
    //    draw); context B, made current on this thread, samples it.
    {
        GLuint texture, fbo;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        GLuint green = program(FULLSCREEN_VS, "#version 330 core\nout vec4 result;void main(){result=vec4(0,1,0,1);}");
        glUseProgram(green);
        glBindBuffer(GL_ARRAY_BUFFER, quad);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        counters(&metal0, &mesa0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        expect_metal("shared_render_a", metal0, mesa0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        GLXContext other = create(d, configs[0], context, True, context_attributes);
        assert(other && glXMakeCurrent(d, w, other));
        glViewport(0, 0, 64, 64);
        GLuint vao2;
        glGenVertexArrays(1, &vao2);
        glBindVertexArray(vao2);
        glBindBuffer(GL_ARRAY_BUFFER, quad);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        glEnableVertexAttribArray(0);
        GLuint sample = program(FULLSCREEN_VS,
            "#version 330 core\nuniform sampler2D t;out vec4 result;void main(){result=texelFetch(t,ivec2(gl_FragCoord.xy),0);}");
        glUseProgram(sample);
        glUniform1i(glGetUniformLocation(sample, "t"), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glClearColor(1, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        expect_pixel("shared_sample_b", 0, 255, 0);
        glDeleteProgram(sample);
        glDeleteVertexArrays(1, &vao2);
        assert(glXMakeCurrent(d, w, context));
        glXDestroyContext(d, other);
        glDeleteProgram(green);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }

    // 6. One point of size 64 at the centre covers the window; gl_PointCoord
    //    is (0.5, 0.5) at its centre pixel.
    {
        GLuint p = program("#version 330 core\nin vec2 position;void main(){gl_PointSize=64.0;gl_Position=vec4(0,0,0,1);}",
                           "#version 330 core\nout vec4 result;void main(){vec2 c=gl_PointCoord;result=vec4(0,(abs(c.x-0.5)<0.1&&abs(c.y-0.5)<0.1)?1.0:0.5,0,1);}");
        glUseProgram(p);
        glEnable(GL_PROGRAM_POINT_SIZE);
        glBindBuffer(GL_ARRAY_BUFFER, quad);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        counters(&metal0, &mesa0);
        glDrawArrays(GL_POINTS, 0, 1);
        expect_metal("program_point_size", metal0, mesa0);
        expect_pixel("program_point_size", 0, 255, 0);
        glDisable(GL_PROGRAM_POINT_SIZE);
        glDeleteProgram(p);
    }

    // 7. A (64x64) rendered green on Metal; B (64x64) holds red from Mesa;
    //    copy the 32x32 block at (16,16) of A to (16,16) of B; B sampled at the
    //    centre is green, at a corner still red.
    {
        GLuint t[2], fbo;
        glGenTextures(2, t);
        unsigned char red[64 * 64 * 4];
        for (int i = 0; i < 64 * 64; i++) { red[i * 4] = 255; red[i * 4 + 1] = 0; red[i * 4 + 2] = 0; red[i * 4 + 3] = 255; }
        for (int i = 0; i < 2; i++) {
            glBindTexture(GL_TEXTURE_2D, t[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, i ? red : NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[0], 0);
        GLuint green = program(FULLSCREEN_VS, "#version 330 core\nout vec4 result;void main(){result=vec4(0,1,0,1);}");
        glUseProgram(green);
        glBindBuffer(GL_ARRAY_BUFFER, quad);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glCopyImageSubData(t[0], GL_TEXTURE_2D, 0, 16, 16, 0, t[1], GL_TEXTURE_2D, 0, 16, 16, 0, 32, 32, 1);
        GLuint sample = program(FULLSCREEN_VS,
            "#version 330 core\nuniform sampler2D s;out vec4 result;void main(){result=texelFetch(s,ivec2(gl_FragCoord.xy),0);}");
        glUseProgram(sample);
        glUniform1i(glGetUniformLocation(sample, "s"), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, t[1]);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        counters(&metal0, &mesa0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        expect_metal("copy_image_gpu", metal0, mesa0);
        expect_pixel("copy_image_gpu", 0, 255, 0);
        unsigned char corner[4] = {0};
        glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, corner);
        printf("copy_image_gpu corner=%u,%u,%u\n", corner[0], corner[1], corner[2]);
        assert(corner[0] > 250 && corner[1] < 5);
        glDeleteProgram(green);
        glDeleteProgram(sample);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(2, t);
    }

    assert(glGetError() == GL_NO_ERROR);
    glXMakeCurrent(d, None, NULL);
    glXDestroyContext(d, context);
    XDestroyWindow(d, w);
    XCloseDisplay(d);
    puts("BLENDER_BRIDGE_CONTRACT_PASS");
    return 0;
}
