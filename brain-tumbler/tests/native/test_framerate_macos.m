// Show Framerate on a Mac: a stand-in for the game shows frames the way SDL does, and the graphics library has to
// draw the number on them and leave OpenGL as it was.
//   clang -arch x86_64 -framework Cocoa -framework OpenGL test_framerate_macos.m -o test && ./test <libpsygraphics.dylib> <picture.ppm>
#define GL_SILENCE_DEPRECATION
#import <Cocoa/Cocoa.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <dlfcn.h>

// The library looks for the game by this name
__attribute__((visibility("default"))) void *gGameApp = NULL;

enum { WIDTH = 1280, HEIGHT = 720 };
static unsigned char g_picture[HEIGHT][WIDTH][4];

static int light_pixels(int from_x, int from_y, int to_x, int to_y) {
    int found = 0;
    for (int y = from_y; y < to_y; y++)
        for (int x = from_x; x < to_x; x++) {
            const unsigned char *p = g_picture[HEIGHT - 1 - y][x];
            if (p[0] > 200 && p[1] > 200 && p[2] > 200) found++;
        }
    return found;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        setenv("PSY_GFX_SHOW_FPS", "1", 1);
        NSOpenGLPixelFormatAttribute wanted[] = {NSOpenGLPFAColorSize, 24, NSOpenGLPFAAllowOfflineRenderers, 0};
        NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:wanted];
        NSOpenGLContext *context = format ? [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil] : nil;
        if (!context) { puts("FAILED: this Mac has no OpenGL"); return 1; }
        [context makeCurrentContext];
        printf("OpenGL %s, %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
        if (!dlopen(argv[1], RTLD_NOW)) { printf("FAILED: %s\n", dlerror()); return 1; }

        GLuint target, buffer;
        glGenFramebuffersEXT(1, &target);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
        glGenRenderbuffersEXT(1, &buffer);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, buffer);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, WIDTH, HEIGHT);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, buffer);
        if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT) { puts("FAILED: no picture to draw on"); return 1; }
        glViewport(0, 0, WIDTH, HEIGHT);

        // Settings a game could have left
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(-3, 5, -2, 7, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(4, 5, 6);
        glMatrixMode(GL_TEXTURE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT_AND_BACK);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_NEVER, 0);
        glBlendFunc(GL_ZERO, GL_ONE);
        glColor4f(0.25f, 0.5f, 0.75f, 1.0f);

        for (int i = 0; i < 80; i++) {
            glClearColor(0.2f, 0.35f, 0.3f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            [context flushBuffer];
            usleep(16000);
        }

        GLint mode = 0, blend = 0;
        GLfloat color[4], projection[16], modelview[16];
        glGetIntegerv(GL_MATRIX_MODE, &mode);
        glGetIntegerv(GL_BLEND_DST, &blend);
        glGetFloatv(GL_CURRENT_COLOR, color);
        glGetFloatv(GL_PROJECTION_MATRIX, projection);
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview);
        int kept = mode == GL_TEXTURE && blend == GL_ONE && color[2] == 0.75f && projection[0] == 0.25f && modelview[12] == 4.0f
            && glIsEnabled(GL_CULL_FACE) && glIsEnabled(GL_ALPHA_TEST) && !glIsEnabled(GL_BLEND);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, g_picture);
        GLenum error = glGetError();

        FILE *out = fopen(argv[2], "wb");
        if (out) {
            fprintf(out, "P6 %d %d 255\n", WIDTH, HEIGHT);
            for (int y = HEIGHT - 1; y >= 0; y--)
                for (int x = 0; x < WIDTH; x++) fwrite(g_picture[y][x], 1, 3, out);
            fclose(out);
        }
        int letters = light_pixels(14, 14, 160, 40), elsewhere = light_pixels(0, 0, WIDTH, HEIGHT) - letters;
        printf("%d light pixels in the corner, %d elsewhere, settings %s, error %u\n", letters, elsewhere, kept ? "kept" : "CHANGED", error);
        if (letters < 100 || elsewhere || !kept || error) { puts("FAILED"); return 1; }
        puts("The framerate is drawn, and OpenGL is as the game left it");
    }
    return 0;
}
